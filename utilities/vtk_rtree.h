/**
 * @file vtk_rtree.h
 * @ingroup visualization
 * @brief Dibuja un `RTree` del repo con VTK: los MBR de cada nivel con su color, los datos y una zona de búsqueda.
 *
 * Solo lo compila el objetivo `make vtk`; el resto del repo no depende de VTK.
 */

#ifndef __VTK_RTREE_H__
#define __VTK_RTREE_H__
#include <sstream>
#include <string>
#include <vtkNew.h>
#include <vtkPoints.h>
#include <vtkCellArray.h>
#include <vtkPolyData.h>
#include <vtkPointData.h>
#include <vtkCellData.h>
#include <vtkUnsignedCharArray.h>
#include <vtkStringArray.h>
#include <vtkSphereSource.h>
#include <vtkGlyph3D.h>
#include <vtkPolyDataMapper.h>
#include <vtkLabeledDataMapper.h>
#include <vtkTextProperty.h>
#include <vtkActor.h>
#include <vtkActor2D.h>
#include <vtkTextActor.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkInteractorStyleImage.h>
#include <vtkWindowToImageFilter.h>
#include <vtkPNGWriter.h>
#include <vtkPolyDataWriter.h>

/** @brief Color de cada nivel: 0 = datos, 1, 2, ... = MBR de las páginas. */
inline void RTreeLevelColor(size_t level, unsigned char rgb[3]) {
    static const unsigned char palette[6][3] = {
        {40, 140, 60}, {50, 110, 220}, {150, 60, 200}, {220, 60, 60}, {230, 140, 0}, {90, 90, 90}};
    size_t k = level < 6 ? level : 5;
    rgb[0] = palette[k][0]; rgb[1] = palette[k][1]; rgb[2] = palette[k][2];
}

/** @brief Agrega el contorno de un rectángulo (agrandado `margin`) como una línea cerrada. */
template <typename Box>
void AddVtkRect(vtkPoints* points, vtkCellArray* lines, vtkUnsignedCharArray* colors,
                const Box& b, double margin, const unsigned char rgb[3]) {
    double x1 = b.minX - margin, y1 = b.minY - margin, x2 = b.maxX + margin, y2 = b.maxY + margin;
    vtkIdType id = points->InsertNextPoint(x1, y1, 0);
    points->InsertNextPoint(x2, y1, 0);
    points->InsertNextPoint(x2, y2, 0);
    points->InsertNextPoint(x1, y2, 0);
    vtkIdType loop[5] = {id, id + 1, id + 2, id + 3, id};
    lines->InsertNextCell(5, loop);
    colors->InsertNextTypedTuple(rgb);
}

/** @brief Datos de la escena: rectángulos (MBR y datos con área), puntos y etiquetas. */
struct VtkRTreeScene {
    vtkNew<vtkPoints>            rectPoints;
    vtkNew<vtkCellArray>         rectLines;
    vtkNew<vtkUnsignedCharArray> rectColors;
    vtkNew<vtkPoints>            dataPoints;    // centro de cada dato
    vtkNew<vtkUnsignedCharArray> dataColors;
    vtkNew<vtkStringArray>       dataLabels;
    VtkRTreeScene() {
        rectColors->SetNumberOfComponents(3);
        dataColors->SetNumberOfComponents(3);
        dataLabels->SetName("lugar");
    }
};

/** @brief Recorre las páginas: cada MBR se dibuja un poco más grande según su nivel, para no tapar a sus hijos. */
template <typename Page, typename Box>
void CollectRTreePage(const Page* page, VtkRTreeScene& scene, const Box* area) {
    unsigned char rgb[3];
    for (size_t i = 0; i < page->size(); ++i) {
        if (!page->isLeaf()) {
            RTreeLevelColor(page->level(), rgb);
            AddVtkRect(scene.rectPoints, scene.rectLines, scene.rectColors, page->box(i), 0.8 * page->level(), rgb);
            CollectRTreePage(page->child(i), scene, area);
            continue;
        }
        const auto& e = page->entry(i).value();
        bool found = area && e.box.intersects(*area);
        unsigned char hit[3] = {240, 120, 0};
        RTreeLevelColor(0, rgb);
        if (e.box.area() > 0)
            AddVtkRect(scene.rectPoints, scene.rectLines, scene.rectColors, e.box, 0.0, found ? hit : rgb);
        scene.dataPoints->InsertNextPoint((e.box.minX + e.box.maxX) / 2, (e.box.minY + e.box.maxY) / 2, 0);
        scene.dataColors->InsertNextTypedTuple(found ? hit : rgb);
        std::ostringstream oss;
        oss << e.value;
        scene.dataLabels->InsertNextValue(oss.str());
    }
}

/**
 * @brief Guarda `tree` en un archivo `.vtk` (formato legacy) para abrirlo en ParaView.
 *
 * Un solo `vtkPolyData`: cada dato es un vértice (celda `VERTICES`) y cada caja una línea cerrada
 * (celda `LINES`). El color y la etiqueta van por celda: primero los datos, luego las cajas.
 * @param tree R-Tree del repo (`RTree<RTreeTraits<V, T>>`).
 * @param file Archivo de salida, por ejemplo `rtree.vtk`.
 * @param area Zona de búsqueda a guardar en rojo; `nullptr` = ninguna.
 */
template <typename Tree>
void SaveRTreeVtk(const Tree& tree, const std::string& file, const typename Tree::Box* area = nullptr) {
    VtkRTreeScene scene;
    if (tree.root() && !tree.root()->empty())
        CollectRTreePage(tree.root(), scene, area);
    if (area) {
        unsigned char red[3] = {220, 0, 0};
        AddVtkRect(scene.rectPoints, scene.rectLines, scene.rectColors, *area, 0.0, red);
    }

    vtkNew<vtkPoints> points;   // primero las esquinas de las cajas, luego los datos
    vtkIdType offset = scene.rectPoints->GetNumberOfPoints();
    for (vtkIdType i = 0; i < offset; ++i)
        points->InsertNextPoint(scene.rectPoints->GetPoint(i));
    vtkNew<vtkCellArray> verts;
    for (vtkIdType i = 0; i < scene.dataPoints->GetNumberOfPoints(); ++i) {
        vtkIdType id = points->InsertNextPoint(scene.dataPoints->GetPoint(i));
        verts->InsertNextCell(1, &id);
    }

    vtkNew<vtkUnsignedCharArray> colors;
    colors->SetName("color");
    colors->SetNumberOfComponents(3);
    vtkNew<vtkStringArray> labels;
    labels->SetName("lugar");
    for (vtkIdType i = 0; i < scene.dataColors->GetNumberOfTuples(); ++i) {
        colors->InsertNextTuple(scene.dataColors->GetTuple(i));
        labels->InsertNextValue(scene.dataLabels->GetValue(i));
    }
    for (vtkIdType i = 0; i < scene.rectColors->GetNumberOfTuples(); ++i) {
        colors->InsertNextTuple(scene.rectColors->GetTuple(i));
        labels->InsertNextValue("");
    }

    vtkNew<vtkPolyData> data;
    data->SetPoints(points);
    data->SetVerts(verts);
    data->SetLines(scene.rectLines);
    data->GetCellData()->SetScalars(colors);
    data->GetCellData()->AddArray(labels);

    vtkNew<vtkPolyDataWriter> writer;
    writer->SetFileName(file.c_str());
    writer->SetInputData(data);
    writer->Write();
}

/**
 * @brief Dibuja `tree` en una ventana, o en `png` si se indica un archivo.
 * @param tree R-Tree del repo (`RTree<RTreeTraits<V, T>>`).
 * @param title Título de la ventana.
 * @param png Archivo de salida; vacío = abrir ventana.
 * @param area Zona de búsqueda a dibujar en rojo; los datos que cruza salen en naranja. `nullptr` = ninguna.
 */
template <typename Tree>
void DrawRTreeVtk(const Tree& tree, const std::string& title, const std::string& png = "",
                  const typename Tree::Box* area = nullptr) {
    VtkRTreeScene scene;
    if (tree.root() && !tree.root()->empty())
        CollectRTreePage(tree.root(), scene, area);
    if (area) {
        unsigned char red[3] = {220, 0, 0};
        AddVtkRect(scene.rectPoints, scene.rectLines, scene.rectColors, *area, 0.0, red);
    }

    vtkNew<vtkRenderer> renderer;
    renderer->SetBackground(1.0, 1.0, 1.0);

    vtkNew<vtkPolyData> rects;
    rects->SetPoints(scene.rectPoints);
    rects->SetLines(scene.rectLines);
    rects->GetCellData()->SetScalars(scene.rectColors);
    vtkNew<vtkPolyDataMapper> rectMapper;
    rectMapper->SetInputData(rects);
    rectMapper->SetScalarModeToUseCellData();
    rectMapper->SetColorModeToDirectScalars();
    vtkNew<vtkActor> rectActor;
    rectActor->SetMapper(rectMapper);
    rectActor->GetProperty()->SetLineWidth(3);
    renderer->AddActor(rectActor);

    vtkNew<vtkPolyData> data;
    data->SetPoints(scene.dataPoints);
    data->GetPointData()->SetScalars(scene.dataColors);
    data->GetPointData()->AddArray(scene.dataLabels);
    vtkNew<vtkSphereSource> sphere;
    sphere->SetRadius(1.2);
    sphere->SetThetaResolution(20);
    sphere->SetPhiResolution(20);
    vtkNew<vtkGlyph3D> dots;
    dots->SetInputData(data);
    dots->SetSourceConnection(sphere->GetOutputPort());
    dots->SetScaleModeToDataScalingOff();
    dots->SetColorModeToColorByScalar();
    vtkNew<vtkPolyDataMapper> dotMapper;
    dotMapper->SetInputConnection(dots->GetOutputPort());
    dotMapper->SetScalarModeToUsePointData();
    dotMapper->SetColorModeToDirectScalars();
    vtkNew<vtkActor> dotActor;
    dotActor->SetMapper(dotMapper);
    renderer->AddActor(dotActor);

    vtkNew<vtkLabeledDataMapper> labelMapper;
    labelMapper->SetInputData(data);
    labelMapper->SetLabelModeToLabelFieldData();
    labelMapper->SetFieldDataName("lugar");
    vtkTextProperty* text = labelMapper->GetLabelTextProperty();
    text->SetFontSize(14);
    text->SetColor(0, 0, 0);
    text->BoldOn();
    text->ShadowOff();
    text->SetJustificationToCentered();
    text->SetLineOffset(-18);
    vtkNew<vtkActor2D> labels;
    labels->SetMapper(labelMapper);
    renderer->AddActor(labels);

    vtkNew<vtkTextActor> legend;  // colores: los mismos de RTreeLevelColor
    legend->SetInput("verde: datos   azul: hojas (nivel 0)   morado: nivel 1   rojo claro: nivel 2\n"
                     "rojo: zona de busqueda   naranja: datos encontrados");
    legend->GetTextProperty()->SetFontSize(14);
    legend->GetTextProperty()->SetColor(0.1, 0.1, 0.1);
    legend->SetDisplayPosition(10, 10);
    renderer->AddViewProp(legend);
    renderer->ResetCamera();

    vtkNew<vtkRenderWindow> window;
    window->AddRenderer(renderer);
    window->SetSize(900, 800);
    window->SetWindowName(title.c_str());

    if (!png.empty()) {
        window->SetOffScreenRendering(1);
        window->Render();
        vtkNew<vtkWindowToImageFilter> grab;
        grab->SetInput(window);
        grab->Update();
        vtkNew<vtkPNGWriter> writer;
        writer->SetFileName(png.c_str());
        writer->SetInputConnection(grab->GetOutputPort());
        writer->Write();
        return;
    }
    vtkNew<vtkRenderWindowInteractor> interactor;
    vtkNew<vtkInteractorStyleImage> style;  // 2D: arrastrar = mover, rueda = zoom
    interactor->SetInteractorStyle(style);
    interactor->SetRenderWindow(window);
    window->Render();
    interactor->Start();
}

#endif // __VTK_RTREE_H__
