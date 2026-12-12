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
#include <vtkPassThroughLayoutStrategy.h>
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
#include <vtkTextActor.h>
#include <vtkCamera.h>
#include <algorithm>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkInteractorStyleTrackballCamera.h>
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

using VtkPath = Vector<VectorAscTraits<size_t>>;  ///< Índices de vértices (el camino o los cerrados).

/** @brief `true` si la arista `u → v` une dos vértices seguidos del camino. */
inline bool OnVtkPath(const VtkPath& path, size_t u, size_t v, bool directed) {
    for (size_t i = 0; i + 1 < path.size(); ++i) {
        size_t a = path[i].getValue(), b = path[i + 1].getValue();
        if ((a == u && b == v) || (!directed && a == v && b == u)) return true;
    }
    return false;
}

/** @brief Estado de un vértice o arista tras la búsqueda; el índice es su color en `kVtkState`. */
enum VtkState { kUnseen, kFrontier, kClosed, kOnPath, kExplored };
/** @brief Color RGB de cada `VtkState`. */
inline const unsigned char kVtkState[5][3] = {
    {185, 185, 185},   // sin visitar
    {245, 200, 0},     // frontera: descubierto, aún en la cola
    {50, 120, 220},    // cerrado: ya expandido
    {30, 170, 80},     // camino
    {240, 140, 30}};   // arista revisada desde un cerrado
/** @brief Nombre de cada `VtkState` para la leyenda. */
inline const char* kVtkStateName[5] = {"sin visitar", "frontera", "cerrado", "camino", "arista revisada"};

/** @brief `true` si `i` está en `list`. */
inline bool InVtkList(const VtkPath& list, size_t i) {
    for (size_t k = 0; k < list.size(); ++k)
        if (list[k].getValue() == i) return true;
    return false;
}

/**
 * @brief Copia vértices y aristas de `graph` a un grafo de VTK, con etiquetas y colores del camino.
 * @return `true` si todos los vértices tienen posición (`place`): se dibujan ahí, escalados a un ancho de 2.
 *         Si falta alguna, se dibujan en círculo.
 */
template <typename Graph, typename VtkGraph>
bool FillVtkGraph(const Graph& graph, VtkGraph* out, const VtkPath& path, const VtkPath& closed) {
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
    vtkNew<vtkUnsignedCharArray> ends;   // 1 = inicio o fin del camino (se marca con un halo)
    ends->SetName("extremo");

    // frontera = vecinos de un cerrado que no se cerraron
    Vector<VectorAscTraits<bool>> frontier;
    for (size_t i = 0; i < graph.size(); ++i) frontier.push_back(false, i);
    for (size_t k = 0; k < closed.size(); ++k)
        for (const auto& edge : graph.edgesOf(closed[k].getValue()))
            frontier[(size_t)edge.getRef()].value() = true;
    for (size_t i = 0; i < graph.size(); ++i) {
        out->AddVertex();
        vertexLabels->InsertNextValue(VtkLabel(graph.vertex(i)));
        VtkState st = InVtkList(path, i) ? kOnPath : InVtkList(closed, i) ? kClosed
                    : frontier[i].value() ? kFrontier : kUnseen;
        vertexColors->InsertNextTypedTuple(kVtkState[st]);
        bool end = path.size() > 0 && (path[0].getValue() == i || path[path.size() - 1].getValue() == i);
        ends->InsertNextValue(end ? 1 : 0);
    }
    for (size_t i = 0; i < graph.size(); ++i)
        for (const auto& edge : graph.edgesOf(i)) {
            size_t to = (size_t)edge.getRef();
            if (!graph.directed() && to < i) continue;  // no dirigido: una sola vez
            out->AddEdge(i, to);
            edgeLabels->InsertNextValue(VtkLabel(edge.getValue()));
            VtkState st = OnVtkPath(path, i, to, graph.directed()) ? kOnPath
                        : InVtkList(closed, i) || InVtkList(closed, to) ? kExplored : kUnseen;
            edgeColors->InsertNextTypedTuple(kVtkState[st]);
        }
    out->GetVertexData()->AddArray(vertexLabels);
    out->GetVertexData()->AddArray(ends);
    out->GetEdgeData()->AddArray(edgeLabels);
    out->GetVertexData()->SetScalars(vertexColors);
    out->GetEdgeData()->SetScalars(edgeColors);

    vtkNew<vtkPoints> points;
    double big = 1;
    for (size_t i = 0; i < graph.size(); ++i) {
        double x, y;
        if (!graph.position(graph.vertex(i), x, y)) return false;
        points->InsertNextPoint(x, y, 0);
        big = std::max(big, std::max(x, y));
    }
    for (vtkIdType i = 0; i < points->GetNumberOfPoints(); ++i) {   // mismo tamaño que el círculo
        double p[3];
        points->GetPoint(i, p);
        points->SetPoint(i, 2 * p[0] / big, 2 * p[1] / big, 0);
    }
    out->SetPoints(points);
    return true;
}

/** @brief Posiciones de los vértices: las del mapa si `placed`; si no, en círculo. */
inline void SetVtkLayout(vtkGraphLayout* layout, bool placed) {
    if (placed) {
        vtkNew<vtkPassThroughLayoutStrategy> keep;
        layout->SetLayoutStrategy(keep);
    } else {
        vtkNew<vtkCircularLayoutStrategy> circle;
        layout->SetLayoutStrategy(circle);
    }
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
inline void BuildVtkScene(vtkRenderer* renderer, vtkGraph* g, bool directed, bool placed) {
    vtkNew<vtkGraphLayout> layout;
    layout->SetInputData(g);
    SetVtkLayout(layout, placed);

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

    // halo gris en el inicio y el fin
    toPoly->Update();
    vtkPolyData* drawn = toPoly->GetOutput();
    auto* ends = vtkUnsignedCharArray::SafeDownCast(drawn->GetPointData()->GetArray("extremo"));
    vtkNew<vtkPoints> haloPoints;
    for (vtkIdType i = 0; ends && i < ends->GetNumberOfTuples(); ++i)
        if (ends->GetValue(i)) haloPoints->InsertNextPoint(drawn->GetPoint(i));
    vtkNew<vtkPolyData> haloData;
    haloData->SetPoints(haloPoints);
    vtkNew<vtkSphereSource> big;
    big->SetRadius(0.085);
    big->SetThetaResolution(24);
    big->SetPhiResolution(24);
    vtkNew<vtkGlyph3D> halos;
    halos->SetInputData(haloData);
    halos->SetSourceConnection(big->GetOutputPort());
    vtkNew<vtkPolyDataMapper> haloMapper;
    haloMapper->SetInputConnection(halos->GetOutputPort());
    vtkNew<vtkActor> haloActor;
    haloActor->SetMapper(haloMapper);
    haloActor->GetProperty()->SetColor(0.45, 0.45, 0.45);
    haloActor->GetProperty()->SetOpacity(0.45);
    renderer->AddActor(haloActor);

    vtkNew<vtkEdgeCenters> centers;
    centers->SetInputConnection(layout->GetOutputPort());
    AddVtkLabels(renderer, toPoly->GetOutputPort(0), "vertice", 18, 0.0, 0.0, 0.0, -28);
    AddVtkLabels(renderer, centers->GetOutputPort(), "arista", 15, 0.75, 0.1, 0.1);
}

/** @brief Texto fijo en la ventana, en (`x`, `y`) píxeles desde abajo a la izquierda; admite varias líneas. */
inline void AddVtkNote(vtkRenderer* renderer, const std::string& text, int x, int y, int size,
                       const unsigned char* rgb = nullptr) {
    if (text.empty()) return;
    vtkNew<vtkTextActor> actor;
    actor->SetInput(text.c_str());
    actor->GetTextProperty()->SetFontSize(size);
    if (rgb) actor->GetTextProperty()->SetColor(rgb[0] / 255.0, rgb[1] / 255.0, rgb[2] / 255.0);
    else actor->GetTextProperty()->SetColor(0.1, 0.1, 0.1);
    actor->GetTextProperty()->BoldOn();
    actor->SetDisplayPosition(x, y);
    renderer->AddViewProp(actor);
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

/** @brief Ubica los vértices (mapa o círculo) y escribe puntos, líneas, colores y etiquetas en `file`. */
inline void WriteVtkGraph(vtkGraph* g, const std::string& file, bool directed, bool placed) {
    vtkNew<vtkGraphLayout> layout;
    layout->SetInputData(g);
    SetVtkLayout(layout, placed);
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
 * @param path Camino a marcar en verde; vacío = ninguno.
 * @param closed Vértices que cerró la búsqueda (azul); sus vecinos sin cerrar son la frontera (amarillo).
 */
template <typename Graph>
void SaveGraphVtk(const Graph& graph, const std::string& file,
                  const Vector<VectorAscTraits<typename Graph::Vertex>>& path = {},
                  const Vector<VectorAscTraits<typename Graph::Vertex>>& closed = {}) {
    VtkPath indexes = VtkPathIndexes(graph, path), done = VtkPathIndexes(graph, closed);
    if (graph.directed()) {
        vtkNew<vtkMutableDirectedGraph> g;
        bool placed = FillVtkGraph(graph, g.GetPointer(), indexes, done);
        WriteVtkGraph(g, file, true, placed);
    } else {
        vtkNew<vtkMutableUndirectedGraph> g;
        bool placed = FillVtkGraph(graph, g.GetPointer(), indexes, done);
        WriteVtkGraph(g, file, false, placed);
    }
}

/**
 * @brief Dibuja `graph` en una ventana, o en `png` si se indica un archivo.
 * @param graph Grafo del repo (`Graph<GraphTraits<V, E>>`).
 * @param title Título de la ventana.
 * @param png Archivo de salida; vacío = abrir ventana.
 * @param path Camino a resaltar en verde (por ejemplo, el de `aStar`); vacío = ninguno.
 * @param closed Vértices que cerró la búsqueda (azul); sus vecinos sin cerrar son la frontera (amarillo).
 * @param note Texto bajo el título.
 */
template <typename Graph>
void DrawGraphVtk(const Graph& graph, const std::string& title, const std::string& png = "",
                  const Vector<VectorAscTraits<typename Graph::Vertex>>& path = {},
                  const Vector<VectorAscTraits<typename Graph::Vertex>>& closed = {}, const std::string& note = "") {
    VtkPath indexes = VtkPathIndexes(graph, path), done = VtkPathIndexes(graph, closed);
    vtkNew<vtkRenderer> renderer;
    renderer->SetBackground(1.0, 1.0, 1.0);
    if (graph.directed()) {
        vtkNew<vtkMutableDirectedGraph> g;
        bool placed = FillVtkGraph(graph, g.GetPointer(), indexes, done);
        BuildVtkScene(renderer, g, true, placed);
    } else {
        vtkNew<vtkMutableUndirectedGraph> g;
        bool placed = FillVtkGraph(graph, g.GetPointer(), indexes, done);
        BuildVtkScene(renderer, g, false, placed);
    }
    renderer->ResetCamera();
    renderer->GetActiveCamera()->Zoom(0.9);
    AddVtkNote(renderer, title, 14, 670, 20);
    AddVtkNote(renderer, note, 14, 645, 14);
    for (size_t k = 0; k < 5; ++k)   // leyenda: sin visitar, frontera, cerrado, camino, arista revisada
        AddVtkNote(renderer, kVtkStateName[k], 14, 14 + 20 * (5 - k), 14, kVtkState[k]);
    AddVtkNote(renderer, "halo gris: inicio y fin", 14, 14, 14, kVtkState[kUnseen]);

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
    vtkNew<vtkInteractorStyleTrackballCamera> style;  // como ParaView: arrastrar = girar, rueda = zoom, Shift+arrastrar = mover, r = reiniciar vista
    interactor->SetInteractorStyle(style);
    interactor->SetRenderWindow(window);
    window->Render();
    interactor->Start();
}

#endif // __VTK_GRAPH_H__
