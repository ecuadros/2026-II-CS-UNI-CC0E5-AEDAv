/**
 * @file vtk_rtree.h
 * @ingroup visualization
 * @brief Dibuja un `RTree` del repo con VTK: los MBR de cada nivel con su color, los datos y una zona de búsqueda.
 *
 * Solo lo compila el objetivo `make vtk`; el resto del repo no depende de VTK.
 */

#ifndef __VTK_RTREE_H__
#define __VTK_RTREE_H__
#include <algorithm>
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
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkWindowToImageFilter.h>
#include <vtkPNGWriter.h>
#include <vtkCamera.h>
#include <vtkPolyDataWriter.h>
#include <vtkAppendPolyData.h>
#include <vtkVectorText.h>
#include <vtkIdList.h>

/**
 * @brief Muestra `renderer` en una ventana (arrastrar = girar, rueda = zoom, r = reiniciar), o lo guarda en `png`.
 */
inline void ShowVtkScene(vtkRenderer* renderer, const std::string& title, const std::string& png) {
    vtkNew<vtkRenderWindow> window;
    window->AddRenderer(renderer);
    window->SetSize(1000, 820);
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
    vtkNew<vtkInteractorStyleTrackballCamera> style;   // como ParaView
    interactor->SetInteractorStyle(style);
    interactor->SetRenderWindow(window);
    window->Render();
    interactor->Start();
}

/** @brief Color de cada nivel: 0 = datos, 1, 2, ... = MBR de las páginas. */
inline void RTreeLevelColor(size_t level, unsigned char rgb[3]) {
    static const unsigned char palette[6][3] = {
        {40, 140, 60}, {50, 110, 220}, {150, 60, 200}, {20, 150, 140}, {230, 140, 0}, {90, 90, 90}};   // sin rojo: es la zona
    size_t k = level < 6 ? level : 5;
    rgb[0] = palette[k][0]; rgb[1] = palette[k][1]; rgb[2] = palette[k][2];
}

/** @brief Agrega el contorno de un rectángulo (agrandado `margin`) a la altura `z` como una línea cerrada. */
template <typename Box>
void AddVtkRect(vtkPoints* points, vtkCellArray* lines, vtkUnsignedCharArray* colors,
                const Box& b, double margin, const unsigned char rgb[3], double z = 0) {
    double x1 = b.lo[0] - margin, y1 = b.lo[1] - margin, x2 = b.hi[0] + margin, y2 = b.hi[1] + margin;
    vtkIdType id = points->InsertNextPoint(x1, y1, z);
    points->InsertNextPoint(x2, y1, z);
    points->InsertNextPoint(x2, y2, z);
    points->InsertNextPoint(x1, y2, z);
    vtkIdType loop[5] = {id, id + 1, id + 2, id + 3, id};
    lines->InsertNextCell(5, loop);
    colors->InsertNextTypedTuple(rgb);
}

/** @brief Datos de la escena: rectángulos (MBR y datos con área), puntos y etiquetas. */
struct VtkRTreeScene {
    vtkNew<vtkPoints>            rectPoints;    ///< Esquinas de los rectángulos.
    vtkNew<vtkCellArray>         rectLines;     ///< Un contorno cerrado por rectángulo.
    vtkNew<vtkUnsignedCharArray> rectColors;    ///< Color de cada contorno ("color").
    vtkNew<vtkPoints>            dataPoints;    ///< Centro de cada dato.
    vtkNew<vtkUnsignedCharArray> dataColors;    ///< Color de cada dato.
    vtkNew<vtkStringArray>       dataLabels;    ///< Nombre de cada dato ("lugar").
    /** @brief Nombra los arreglos para que ParaView los reconozca. */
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
        scene.dataPoints->InsertNextPoint((e.box.lo[0] + e.box.hi[0]) / 2, (e.box.lo[1] + e.box.hi[1]) / 2, 0);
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
    const unsigned char red[3] = {220, 0, 0};
    VtkRTreeScene scene;
    if (tree.root() && !tree.root()->empty())
        CollectRTreePage(tree.root(), scene, area);
    if (area) AddVtkRect(scene.rectPoints, scene.rectLines, scene.rectColors, *area, 0.0, red);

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
    const unsigned char red[3] = {220, 0, 0};
    VtkRTreeScene scene;
    if (tree.root() && !tree.root()->empty())
        CollectRTreePage(tree.root(), scene, area);
    if (area) AddVtkRect(scene.rectPoints, scene.rectLines, scene.rectColors, *area, 0.0, red);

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
    ShowVtkScene(renderer, title, png);
}

// ---------------------------------------------------------------- vista 3D con cajas

const double kDataHeight  = 4;   ///< Vista por niveles: alto del bloque de cada dato.
const double kLevelHeight = 9;   ///< Vista por niveles: cuánto más alto es el MBR de cada nivel.
const size_t kVtkLevels   = 6;   ///< Niveles con capa propia (los más altos comparten la última).

/** @brief Una capa de la escena 3D: solo aristas o solo caras, con un color por celda. */
struct VtkLayer {
    vtkNew<vtkPoints>            points;    ///< Vértices de las celdas.
    vtkNew<vtkCellArray>         cells;     ///< Caras o aristas.
    vtkNew<vtkUnsignedCharArray> colors;    ///< Color RGB de cada celda ("color").
    bool faces = false;                     ///< `true` = caras; `false` = aristas.
    /** @brief Capa vacía con el arreglo "color". */
    VtkLayer() {
        colors->SetName("color");
        colors->SetNumberOfComponents(3);
    }
    bool empty() const { return cells->GetNumberOfCells() == 0; }   ///< `true` si no tiene celdas.
    /** @brief La capa como `vtkPolyData`, lista para un actor o para guardarla. */
    void fill(vtkPolyData* data) const {
        data->SetPoints(points);
        if (faces) data->SetPolys(cells);
        else data->SetLines(cells);
        data->GetCellData()->SetScalars(colors);
    }
};

/** @brief Agrega la caja `lo`–`hi`: 6 caras si la capa es de caras, 12 aristas si no. */
inline void AddVtkBox(VtkLayer& layer, const double lo[3], const double hi[3], const unsigned char rgb[3]) {
    static const size_t quads[6][4] = {{0, 1, 3, 2}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 3, 7, 5}};
    static const size_t edges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3},
                                        {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    vtkIdType id[8];
    for (size_t c = 0; c < 8; ++c)   // esquina c: bit 0 = x, bit 1 = y, bit 2 = z
        id[c] = layer.points->InsertNextPoint(c & 1 ? hi[0] : lo[0], c & 2 ? hi[1] : lo[1], c & 4 ? hi[2] : lo[2]);
    if (layer.faces) {
        for (size_t f = 0; f < 6; ++f) {
            vtkIdType quad[4] = {id[quads[f][0]], id[quads[f][1]], id[quads[f][2]], id[quads[f][3]]};
            layer.cells->InsertNextCell(4, quad);
            layer.colors->InsertNextTypedTuple(rgb);
        }
        return;
    }
    for (size_t e = 0; e < 12; ++e) {
        vtkIdType line[2] = {id[edges[e][0]], id[edges[e][1]]};
        layer.cells->InsertNextCell(2, line);
        layer.colors->InsertNextTypedTuple(rgb);
    }
}

/**
 * @brief Escribe `text` como geometría (letras en 3D) centrada en (`cx`, `cy`) a la altura `z`.
 *
 * Así los nombres viajan dentro del `.vtk` y ParaView los muestra sin configurar etiquetas.
 * @param layer Capa de caras donde se agregan las letras.
 * @param text Texto a escribir.
 * @param cx Centro x del texto.
 * @param cy Centro y del texto.
 * @param z Altura del texto.
 * @param rgb Color de las letras.
 * @param size Alto de las letras, en unidades del mapa.
 */
inline void AddVtkText3D(VtkLayer& layer, const std::string& text, double cx, double cy, double z,
                         const unsigned char rgb[3], double size = 3.2) {
    vtkNew<vtkVectorText> letters;
    letters->SetText(text.c_str());
    letters->Update();
    vtkPolyData* glyphs = letters->GetOutput();
    double b[6];
    glyphs->GetBounds(b);
    double scale = size / (b[3] - b[2] > 0 ? b[3] - b[2] : 1);
    double dx = (b[0] + b[1]) / 2, dy = (b[2] + b[3]) / 2;
    vtkIdType first = layer.points->GetNumberOfPoints();
    for (vtkIdType i = 0; i < glyphs->GetNumberOfPoints(); ++i) {
        double p[3];
        glyphs->GetPoint(i, p);
        layer.points->InsertNextPoint(cx + (p[0] - dx) * scale, cy + (p[1] - dy) * scale, z);
    }
    vtkCellArray* polys = glyphs->GetPolys();
    vtkNew<vtkIdList> ids;
    polys->InitTraversal();
    while (polys->GetNextCell(ids)) {
        for (vtkIdType k = 0; k < ids->GetNumberOfIds(); ++k) ids->SetId(k, ids->GetId(k) + first);
        layer.cells->InsertNextCell(ids);
        layer.colors->InsertNextTypedTuple(rgb);
    }
}

/**
 * @brief Escena 3D del R-Tree, separada en capas.
 *
 * R-Tree 2D: x e y son el mapa y la altura muestra el nivel; cada MBR es más alto que sus hijos.
 * R-Tree 3D: cada caja usa su x, y, z reales. En ambos, la zona de búsqueda es un prisma rojo transparente.
 */
struct VtkRTree3D {
    VtkLayer dataFaces;                      ///< Caras de los datos (naranja si se encontraron).
    VtkLayer dataEdges;                      ///< Aristas de los datos.
    VtkLayer zoneFaces;                      ///< Caras de la zona de búsqueda.
    VtkLayer zoneEdges;                      ///< Aristas de la zona de búsqueda.
    VtkLayer pruned;                         ///< MBR que la búsqueda descarta (gris).
    VtkLayer names;                          ///< Nombres en 3D, solo para el `.vtk`.
    VtkLayer mbr[kVtkLevels];                ///< Aristas de los MBR, una capa por nivel.
    vtkNew<vtkPoints>      labelPoints;      ///< Dónde va la etiqueta de cada dato.
    vtkNew<vtkStringArray> labels;           ///< Texto de cada etiqueta ("lugar").
    size_t levels = 0;                       ///< Niveles de MBR que hay.
    /** @brief Marca qué capas son de caras y nombra las etiquetas. */
    VtkRTree3D() {
        dataFaces.faces = zoneFaces.faces = names.faces = true;
        labels->SetName("lugar");
    }
};

/**
 * @brief Recorre las páginas y agrega a `scene` una caja por dato y por MBR.
 *
 * En un R-Tree 3D la altura es la z real de cada caja. En uno 2D la altura muestra el nivel:
 * los datos son bloques bajos y cada MBR es más alto que los de sus hijos.
 */
template <typename Page, typename Box>
void CollectRTreeBoxes(const Page* page, VtkRTree3D& scene, const Box* area) {
    constexpr bool real3D = Box::dimension == 3;
    unsigned char rgb[3];
    const unsigned char found[3] = {240, 120, 0}, edge[3] = {30, 70, 40}, gray[3] = {120, 120, 120};
    for (size_t i = 0; i < page->size(); ++i) {
        if (!page->isLeaf()) {
            const Box& b = page->box(i);
            size_t level = page->level() < kVtkLevels ? page->level() : kVtkLevels - 1;
            double m = (real3D ? 0.6 : 1.2) * level;   // margen: el MBR padre queda por fuera de sus hijos
            double lo[3] = {b.lo[0] - m, b.lo[1] - m, -0.6 * level};
            double hi[3] = {b.hi[0] + m, b.hi[1] + m, kDataHeight + kLevelHeight * level};
            if constexpr (real3D) {
                lo[2] = b.lo[2] - m;
                hi[2] = b.hi[2] + m;
            }
            RTreeLevelColor(level, rgb);
            bool skip = area && !b.intersects(*area);   // la búsqueda no entra a esta página
            AddVtkBox(skip ? scene.pruned : scene.mbr[level], lo, hi, skip ? gray : rgb);
            if (level > scene.levels) scene.levels = level;
            CollectRTreeBoxes(page->child(i), scene, area);
            continue;
        }
        const auto& e = page->entry(i).value();
        double cx = (e.box.lo[0] + e.box.hi[0]) / 2, cy = (e.box.lo[1] + e.box.hi[1]) / 2;
        double hx = std::max((e.box.hi[0] - e.box.lo[0]) / 2, 1.2), hy = std::max((e.box.hi[1] - e.box.lo[1]) / 2, 1.2);
        double lo[3] = {cx - hx, cy - hy, 0}, hi[3] = {cx + hx, cy + hy, kDataHeight};   // un punto: bloque mínimo
        if constexpr (real3D) {
            double cz = (e.box.lo[2] + e.box.hi[2]) / 2, hz = std::max((e.box.hi[2] - e.box.lo[2]) / 2, 0.6);
            lo[2] = cz - hz;
            hi[2] = cz + hz;
        }
        RTreeLevelColor(0, rgb);
        bool hit = area && e.box.intersects(*area);
        AddVtkBox(scene.dataFaces, lo, hi, hit ? found : rgb);
        AddVtkBox(scene.dataEdges, lo, hi, edge);
        scene.labelPoints->InsertNextPoint(cx, cy, real3D ? (lo[2] + hi[2]) / 2 : hi[2] + 1);   // 3D: al centro de su cubo
        std::ostringstream oss;
        oss << e.value;
        scene.labels->InsertNextValue(oss.str());
        const unsigned char ink[3] = {20, 20, 20};
        const unsigned char white[3] = {255, 255, 255};
        if constexpr (real3D) AddVtkText3D(scene.names, oss.str(), cx, cy, hi[2] + 0.3, white, 1.1);   // sobre su tapa
        else AddVtkText3D(scene.names, oss.str(), cx, cy + hy + 2.8, hi[2] + 0.1, ink);           // junto al bloque
    }
}

/** @brief Construye la escena 3D de `tree`, con la zona de búsqueda `area` si se indica. */
template <typename Tree>
void BuildRTree3D(const Tree& tree, VtkRTree3D& scene, const typename Tree::Box* area) {
    if (tree.root() && !tree.root()->empty())
        CollectRTreeBoxes(tree.root(), scene, area);
    if (!area) return;
    const unsigned char red[3] = {220, 0, 0};
    double lo[3] = {area->lo[0], area->lo[1], -1};
    double hi[3] = {area->hi[0], area->hi[1], kDataHeight + kLevelHeight * scene.levels + 1};
    if constexpr (Tree::Box::dimension == 3) {   // la zona también es un cubo
        lo[2] = area->lo[2];
        hi[2] = area->hi[2];
    }
    AddVtkBox(scene.zoneFaces, lo, hi, red);
    AddVtkBox(scene.zoneEdges, lo, hi, red);
}

/** @brief Agrega una capa como actor: `width` = grosor de las líneas, `opacity` = 1 opaca, 0 invisible. */
inline void AddVtkLayer(vtkRenderer* renderer, const VtkLayer& layer, double width, double opacity) {
    if (layer.empty()) return;
    vtkNew<vtkPolyData> data;
    layer.fill(data);
    vtkNew<vtkPolyDataMapper> mapper;
    mapper->SetInputData(data);
    mapper->SetScalarModeToUseCellData();
    mapper->SetColorModeToDirectScalars();
    vtkNew<vtkActor> actor;
    actor->SetMapper(mapper);
    actor->GetProperty()->SetLineWidth(width);
    actor->GetProperty()->SetOpacity(opacity);
    actor->GetProperty()->SetAmbient(0.35);   // colores vivos aunque la cara no mire a la luz
    renderer->AddActor(actor);
}

/** @brief Texto en pantalla, en la posición (x, y) desde abajo a la izquierda. */
inline void AddVtkText(vtkRenderer* renderer, const std::string& text, int x, int y, const unsigned char rgb[3],
                       int size = 16) {
    vtkNew<vtkTextActor> actor;
    actor->SetInput(text.c_str());
    actor->GetTextProperty()->SetFontSize(size);
    actor->GetTextProperty()->SetColor(rgb[0] / 255.0, rgb[1] / 255.0, rgb[2] / 255.0);
    actor->GetTextProperty()->BoldOn();
    actor->SetDisplayPosition(x, y);
    renderer->AddViewProp(actor);
}

/**
 * @brief Dibuja `tree` en 3D con cajas: datos como bloques y MBR como cajas que envuelven a sus hijos.
 * @param tree R-Tree del repo (`RTree<RTreeTraits<V, T>>`).
 * @param title Título.
 * @param png Archivo de salida; vacío = abrir ventana (arrastrar = girar).
 * @param area Zona de búsqueda: prisma rojo; los datos que cruza en naranja y los MBR que poda en gris.
 */
template <typename Tree>
void DrawRTreeBoxes(const Tree& tree, const std::string& title, const std::string& png = "",
                    const typename Tree::Box* area = nullptr) {
    VtkRTree3D scene;
    BuildRTree3D(tree, scene, area);

    vtkNew<vtkRenderer> renderer;
    renderer->SetBackground(1.0, 1.0, 1.0);
    AddVtkLayer(renderer, scene.dataFaces, 1, Tree::Box::dimension == 3 ? 0.75 : 0.9);
    AddVtkLayer(renderer, scene.dataEdges, 1.5, 1);
    AddVtkLayer(renderer, scene.pruned, 2, 0.9);
    for (size_t level = 1; level <= scene.levels; ++level)
        AddVtkLayer(renderer, scene.mbr[level], 1.5 + 1.5 * level, 1);
    AddVtkLayer(renderer, scene.zoneFaces, 1, 0.12);
    AddVtkLayer(renderer, scene.zoneEdges, 2.5, 1);

    vtkNew<vtkPolyData> labelData;
    labelData->SetPoints(scene.labelPoints);
    labelData->GetPointData()->AddArray(scene.labels);
    vtkNew<vtkLabeledDataMapper> labelMapper;
    labelMapper->SetInputData(labelData);
    labelMapper->SetLabelModeToLabelFieldData();
    labelMapper->SetFieldDataName("lugar");
    labelMapper->GetLabelTextProperty()->SetFontSize(13);
    labelMapper->GetLabelTextProperty()->SetColor(0.1, 0.1, 0.1);
    labelMapper->GetLabelTextProperty()->SetJustificationToCentered();
    labelMapper->GetLabelTextProperty()->ShadowOff();
    vtkNew<vtkActor2D> labelActor;
    labelActor->SetMapper(labelMapper);
    renderer->AddViewProp(labelActor);

    // Leyenda: un renglón por nivel con su color
    const unsigned char black[3] = {30, 30, 30}, gray[3] = {140, 140, 140}, red[3] = {220, 0, 0},
                        orange[3] = {240, 120, 0};
    unsigned char rgb[3];
    int y = 14;
    AddVtkText(renderer, "arrastrar = girar   rueda = zoom   Shift+arrastrar = mover   r = reiniciar", 14, y, gray, 13);
    y += 26;
    if (area) {
        AddVtkText(renderer, "gris: MBR que la busqueda descarta", 14, y, gray);
        AddVtkText(renderer, "naranja: datos encontrados", 14, y += 22, orange);
        AddVtkText(renderer, "rojo: zona de busqueda", 14, y += 22, red);
        y += 22;
    }
    RTreeLevelColor(0, rgb);
    AddVtkText(renderer, Tree::Box::dimension == 3 ? "datos (cubos con x, y, z reales)" : "datos (bloques; altura = nivel)",
               14, y, rgb);
    for (size_t level = 1; level <= scene.levels; ++level) {
        RTreeLevelColor(level, rgb);
        AddVtkText(renderer, level == 1 ? "MBR de las hojas (nivel 0)" : "MBR nivel " + std::to_string(level - 1),
                   14, y += 22, rgb);   // misma numeración que la vista 2D y print_tree
    }
    AddVtkText(renderer, title, 14, 780, black, 20);

    renderer->ResetCamera();
    vtkCamera* camera = renderer->GetActiveCamera();
    if constexpr (Tree::Box::dimension == 3) {   // z hacia arriba, mirando desde el suroeste y desde arriba
        double b[6];
        renderer->ComputeVisiblePropBounds(b);
        double c[3] = {(b[0] + b[1]) / 2, (b[2] + b[3]) / 2, (b[4] + b[5]) / 2};
        double d = std::max(b[1] - b[0], b[3] - b[2]);
        camera->SetFocalPoint(c);
        camera->SetPosition(c[0] - 0.8 * d, c[1] - 1.5 * d, c[2] + 1.1 * d);
        camera->SetViewUp(0, 0, 1);
    } else {                                     // vista inclinada: se ven las alturas desde el inicio
        camera->Elevation(-55);
        camera->Azimuth(-25);
        camera->OrthogonalizeViewUp();
    }
    renderer->ResetCamera();
    camera->Zoom(Tree::Box::dimension == 3 ? 0.85 : 1.15);   // 3D: más lejos, la leyenda no tapa la esquina
    ShowVtkScene(renderer, title, png);
}

/** @brief Guarda la escena 3D de `tree`, con los nombres en 3D, en un `.vtk` para ParaView (colorear por "color" sin "Map Scalars"). */
template <typename Tree>
void SaveRTreeBoxesVtk(const Tree& tree, const std::string& file, const typename Tree::Box* area = nullptr) {
    VtkRTree3D scene;
    BuildRTree3D(tree, scene, area);
    vtkNew<vtkAppendPolyData> all;
    VtkLayer* layers[] = {&scene.dataFaces, &scene.dataEdges, &scene.pruned, &scene.zoneEdges, &scene.names};
    vtkNew<vtkPolyData> parts[5 + kVtkLevels];
    size_t n = 0;
    for (VtkLayer* layer : layers)
        if (!layer->empty()) { layer->fill(parts[n]); all->AddInputData(parts[n++]); }
    for (size_t level = 1; level <= scene.levels; ++level) {
        scene.mbr[level].fill(parts[n]);
        all->AddInputData(parts[n++]);
    }
    all->Update();
    vtkNew<vtkPolyDataWriter> writer;
    writer->SetFileName(file.c_str());
    writer->SetInputConnection(all->GetOutputPort());
    writer->Write();
}

#endif // __VTK_RTREE_H__
