/**
 * @file vtk_graph.h
 * @ingroup visualization
 * @brief Dibuja cualquier `Graph` del repo con VTK: vértices en círculo, aristas, flechas y etiquetas.
 *
 * Solo lo compila el objetivo `make vtk`; el resto del repo no depende de VTK.
 */

#ifndef __VTK_GRAPH_H__
#define __VTK_GRAPH_H__
#include <sstream>
#include <string>
#include <vtkNew.h>
#include <vtkMutableDirectedGraph.h>
#include <vtkMutableUndirectedGraph.h>
#include <vtkStringArray.h>
#include <vtkUnsignedCharArray.h>
#include "../containers/vector.h"
#include <vtkDataSetAttributes.h>
#include <vtkGraphLayout.h>
#include <vtkCircularLayoutStrategy.h>
#include <vtkGraphToPolyData.h>
#include <vtkEdgeCenters.h>
#include <vtkGlyphSource2D.h>
#include <vtkSphereSource.h>
#include <vtkGlyph3D.h>
#include <vtkPolyDataMapper.h>
#include <vtkLabeledDataMapper.h>
#include <vtkTextProperty.h>
#include <vtkActor.h>
#include <vtkActor2D.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkInteractorStyleImage.h>
#include <vtkWindowToImageFilter.h>
#include <vtkPNGWriter.h>
#include <vtkPolyDataWriter.h>
#include <vtkPolyData.h>
#include <vtkCellArray.h>
#include <vtkCellData.h>
#include <vtkPointData.h>
#include <vtkIdList.h>
#include <cmath>

/** @brief Convierte un valor a texto para las etiquetas. */
template <typename T>
std::string VtkLabel(const T& value) {
    std::ostringstream oss;
    oss << value;
    return oss.str();
}

using VtkPath = Vector<VectorAscTraits<size_t>>;  // índices de los vértices del camino

/** @brief `true` si la arista `u → v` une dos vértices seguidos del camino. */
inline bool OnVtkPath(const VtkPath& path, size_t u, size_t v, bool directed) {
    for (size_t i = 0; i + 1 < path.size(); ++i) {
        size_t a = path[i].getValue(), b = path[i + 1].getValue();
        if ((a == u && b == v) || (!directed && a == v && b == u)) return true;
    }
    return false;
}

/** @brief Agrega un color RGB al arreglo. */
inline void AddVtkColor(vtkUnsignedCharArray* colors, bool highlight) {
    unsigned char normal[3] = {50, 120, 220}, path[3] = {240, 120, 0};
    colors->InsertNextTypedTuple(highlight ? path : normal);
}

/** @brief Copia vértices y aristas de `graph` a un grafo de VTK, con etiquetas y colores del camino. */
template <typename Graph, typename VtkGraph>
void FillVtkGraph(const Graph& graph, VtkGraph* out, const VtkPath& path) {
    vtkNew<vtkUnsignedCharArray> vertexColors;
    vertexColors->SetName("color");
    vertexColors->SetNumberOfComponents(3);
    vtkNew<vtkUnsignedCharArray> edgeColors;
    edgeColors->SetName("color");
    edgeColors->SetNumberOfComponents(3);
    vtkNew<vtkStringArray> vertexLabels;
    vertexLabels->SetName("vertice");
    vtkNew<vtkStringArray> edgeLabels;
    edgeLabels->SetName("arista");

    for (size_t i = 0; i < graph.size(); ++i) {
        out->AddVertex();
        vertexLabels->InsertNextValue(VtkLabel(graph.vertex(i)));
        bool inPath = false;
        for (size_t k = 0; k < path.size(); ++k)
            if (path[k].getValue() == i) inPath = true;
        AddVtkColor(vertexColors, inPath);
    }
    for (size_t i = 0; i < graph.size(); ++i)
        for (const auto& edge : graph.edgesOf(i)) {
            size_t to = (size_t)edge.getRef();
            if (!graph.directed() && to < i) continue;  // no dirigido: una sola vez
            out->AddEdge(i, to);
            edgeLabels->InsertNextValue(VtkLabel(edge.getValue()));
            AddVtkColor(edgeColors, OnVtkPath(path, i, to, graph.directed()));
        }
    out->GetVertexData()->AddArray(vertexLabels);
    out->GetEdgeData()->AddArray(edgeLabels);
    out->GetVertexData()->SetScalars(vertexColors);
    out->GetEdgeData()->SetScalars(edgeColors);
}

/** @brief Etiquetas de un arreglo de datos (`name`) sobre los puntos de `port`. */
inline void AddVtkLabels(vtkRenderer* renderer, vtkAlgorithmOutput* port, const char* name,
                         int size, double r, double g, double b, double lift = 0) {
    vtkNew<vtkLabeledDataMapper> mapper;
    mapper->SetInputConnection(port);
    mapper->SetLabelModeToLabelFieldData();
    mapper->SetFieldDataName(name);
    vtkTextProperty* text = mapper->GetLabelTextProperty();
    text->SetFontSize(size);
    text->SetColor(r, g, b);
    text->BoldOn();
    text->ShadowOff();
    text->SetJustificationToCentered();
    text->SetVerticalJustificationToCentered();
    text->SetLineOffset(lift);  // sube la etiqueta para no tapar la esfera
    vtkNew<vtkActor2D> actor;
    actor->SetMapper(mapper);
    renderer->AddActor(actor);
}

/** @brief Arma la escena: aristas, flechas (si es dirigido), vértices y etiquetas. */
inline void BuildVtkScene(vtkRenderer* renderer, vtkGraph* g, bool directed) {
    vtkNew<vtkGraphLayout> layout;
    layout->SetInputData(g);
    vtkNew<vtkCircularLayoutStrategy> circle;
    layout->SetLayoutStrategy(circle);

    vtkNew<vtkGraphToPolyData> toPoly;
    toPoly->SetInputConnection(layout->GetOutputPort());
    toPoly->EdgeGlyphOutputOn();
    toPoly->SetEdgeGlyphPosition(0.85);

    vtkNew<vtkPolyDataMapper> edgeMapper;
    edgeMapper->SetInputConnection(toPoly->GetOutputPort(0));
    edgeMapper->SetScalarModeToUseCellData();
    edgeMapper->SetColorModeToDirectScalars();
    vtkNew<vtkActor> edges;
    edges->SetMapper(edgeMapper);
    edges->GetProperty()->SetLineWidth(4);
    renderer->AddActor(edges);

    if (directed) {
        vtkNew<vtkGlyphSource2D> arrow;
        arrow->SetGlyphTypeToEdgeArrow();
        arrow->SetScale(0.12);
        arrow->FilledOn();
        vtkNew<vtkGlyph3D> arrows;
        arrows->SetInputConnection(0, toPoly->GetOutputPort(1));
        arrows->SetInputConnection(1, arrow->GetOutputPort());
        arrows->SetScaleModeToDataScalingOff();  // el tamaño no depende del color
        arrows->SetColorModeToColorByScalar();
        vtkNew<vtkPolyDataMapper> arrowMapper;
        arrowMapper->SetInputConnection(arrows->GetOutputPort());
        arrowMapper->SetScalarModeToUsePointData();
        arrowMapper->SetColorModeToDirectScalars();
        vtkNew<vtkActor> arrowActor;
        arrowActor->SetMapper(arrowMapper);
        arrowActor->GetProperty()->SetLineWidth(3);
        renderer->AddActor(arrowActor);
    }

    vtkNew<vtkSphereSource> sphere;
    sphere->SetRadius(0.05);
    sphere->SetThetaResolution(24);
    sphere->SetPhiResolution(24);
    vtkNew<vtkGlyph3D> vertices;
    vertices->SetInputConnection(0, toPoly->GetOutputPort(0));
    vertices->SetInputConnection(1, sphere->GetOutputPort());
    vertices->ScalingOff();
    vertices->SetColorModeToColorByScalar();
    vtkNew<vtkPolyDataMapper> vertexMapper;
    vertexMapper->SetInputConnection(vertices->GetOutputPort());
    vertexMapper->SetScalarModeToUsePointData();
    vertexMapper->SetColorModeToDirectScalars();
    vtkNew<vtkActor> vertexActor;
    vertexActor->SetMapper(vertexMapper);
    renderer->AddActor(vertexActor);

    vtkNew<vtkEdgeCenters> centers;
    centers->SetInputConnection(layout->GetOutputPort());
    AddVtkLabels(renderer, toPoly->GetOutputPort(0), "vertice", 18, 0.0, 0.0, 0.0, -28);
    AddVtkLabels(renderer, centers->GetOutputPort(), "arista", 15, 0.75, 0.1, 0.1);
}

/** @brief Pasa el camino de vértices a sus índices en `graph`. */
template <typename Graph>
VtkPath VtkPathIndexes(const Graph& graph, const Vector<VectorAscTraits<typename Graph::Vertex>>& path) {
    VtkPath indexes;
    for (size_t k = 0; k < path.size(); ++k) {
        size_t i;
        if (graph.indexOf(path[k].getValue(), i)) indexes.push_back(i, k);
    }
    return indexes;
}

/** @brief Agrega a cada arista una punta de flecha (dos trazos en V) con el color de la arista. */
inline void AddVtkArrowHeads(vtkPolyData* poly) {
    vtkCellArray* lines = poly->GetLines();
    vtkPoints* points = poly->GetPoints();
    auto* colors = vtkUnsignedCharArray::SafeDownCast(poly->GetCellData()->GetArray("color"));
    auto* labels = vtkStringArray::SafeDownCast(poly->GetCellData()->GetAbstractArray("arista"));
    vtkIdType edges = lines->GetNumberOfCells();
    vtkNew<vtkIdList> ids;
    for (vtkIdType c = 0; c < edges; ++c) {
        lines->GetCellAtId(c, ids);
        double a[3], b[3];
        points->GetPoint(ids->GetId(0), a);
        points->GetPoint(ids->GetId(ids->GetNumberOfIds() - 1), b);
        double dx = b[0] - a[0], dy = b[1] - a[1], len = std::sqrt(dx * dx + dy * dy);
        if (len == 0) continue;
        dx /= len; dy /= len;
        double size = 0.08, tip[3] = {a[0] + 0.85 * (b[0] - a[0]), a[1] + 0.85 * (b[1] - a[1]), 0};
        vtkIdType v[3];
        v[0] = points->InsertNextPoint(tip[0] - size * (dx + 0.5 * dy), tip[1] - size * (dy - 0.5 * dx), 0);
        v[1] = points->InsertNextPoint(tip);
        v[2] = points->InsertNextPoint(tip[0] - size * (dx - 0.5 * dy), tip[1] - size * (dy + 0.5 * dx), 0);
        lines->InsertNextCell(3, v);
        if (colors) colors->InsertNextTuple(colors->GetTuple(c));
        if (labels) labels->InsertNextValue("");
    }
    // los puntos nuevos también necesitan color y etiqueta (vacía)
    auto* pointColors = vtkUnsignedCharArray::SafeDownCast(poly->GetPointData()->GetArray("color"));
    auto* pointLabels = vtkStringArray::SafeDownCast(poly->GetPointData()->GetAbstractArray("vertice"));
    unsigned char gray[3] = {120, 120, 120};
    for (vtkIdType i = pointColors ? pointColors->GetNumberOfTuples() : 0; pointColors && i < points->GetNumberOfPoints(); ++i)
        pointColors->InsertNextTypedTuple(gray);
    for (vtkIdType i = pointLabels ? pointLabels->GetNumberOfValues() : 0; pointLabels && i < points->GetNumberOfPoints(); ++i)
        pointLabels->InsertNextValue("");
}

/** @brief Ubica los vértices en círculo y escribe puntos, líneas, colores y etiquetas en `file`. */
inline void WriteVtkGraph(vtkGraph* g, const std::string& file, bool directed) {
    vtkNew<vtkGraphLayout> layout;
    layout->SetInputData(g);
    vtkNew<vtkCircularLayoutStrategy> circle;
    layout->SetLayoutStrategy(circle);
    vtkNew<vtkGraphToPolyData> toPoly;
    toPoly->SetInputConnection(layout->GetOutputPort());
    toPoly->Update();
    vtkNew<vtkPolyData> poly;
    poly->DeepCopy(toPoly->GetOutput());
    if (directed) AddVtkArrowHeads(poly);
    vtkNew<vtkPolyDataWriter> writer;
    writer->SetFileName(file.c_str());
    writer->SetInputData(poly);
    writer->Write();
}

/**
 * @brief Guarda `graph` en un archivo `.vtk` (formato legacy) para abrirlo en ParaView.
 *
 * Si es dirigido, cada arista lleva su punta de flecha como dos trazos, así ParaView la muestra sin filtros.
 * @param graph Grafo del repo (`Graph<GraphTraits<V, E>>`).
 * @param file Archivo de salida, por ejemplo `grafo.vtk`.
 * @param path Camino a marcar con el color naranja; vacío = ninguno.
 */
template <typename Graph>
void SaveGraphVtk(const Graph& graph, const std::string& file,
                  const Vector<VectorAscTraits<typename Graph::Vertex>>& path = {}) {
    VtkPath indexes = VtkPathIndexes(graph, path);
    if (graph.directed()) {
        vtkNew<vtkMutableDirectedGraph> g;
        FillVtkGraph(graph, g.GetPointer(), indexes);
        WriteVtkGraph(g, file, true);
    } else {
        vtkNew<vtkMutableUndirectedGraph> g;
        FillVtkGraph(graph, g.GetPointer(), indexes);
        WriteVtkGraph(g, file, false);
    }
}

/**
 * @brief Dibuja `graph` en una ventana, o en `png` si se indica un archivo.
 * @param graph Grafo del repo (`Graph<GraphTraits<V, E>>`).
 * @param title Título de la ventana.
 * @param png Archivo de salida; vacío = abrir ventana.
 * @param path Camino a resaltar en naranja (por ejemplo, el de `aStar`); vacío = ninguno.
 */
template <typename Graph>
void DrawGraphVtk(const Graph& graph, const std::string& title, const std::string& png = "",
                  const Vector<VectorAscTraits<typename Graph::Vertex>>& path = {}) {
    VtkPath indexes = VtkPathIndexes(graph, path);
    vtkNew<vtkRenderer> renderer;
    renderer->SetBackground(1.0, 1.0, 1.0);
    if (graph.directed()) {
        vtkNew<vtkMutableDirectedGraph> g;
        FillVtkGraph(graph, g.GetPointer(), indexes);
        BuildVtkScene(renderer, g, true);
    } else {
        vtkNew<vtkMutableUndirectedGraph> g;
        FillVtkGraph(graph, g.GetPointer(), indexes);
        BuildVtkScene(renderer, g, false);
    }
    renderer->ResetCamera();

    vtkNew<vtkRenderWindow> window;
    window->AddRenderer(renderer);
    window->SetSize(800, 700);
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

#endif // __VTK_GRAPH_H__
