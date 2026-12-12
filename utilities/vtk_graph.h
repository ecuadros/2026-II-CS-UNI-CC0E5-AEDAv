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
#include <functional>
#include <vtkCommand.h>
#include <vtkSmartPointer.h>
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
enum VtkState { kUnseen, kFrontier, kClosed, kOnPath, kExplored, kCurrent };
/** @brief Cantidad de estados (filas de `kVtkState`). */
inline constexpr size_t kVtkStates = 6;
/** @brief Color RGB de cada `VtkState`. */
inline const unsigned char kVtkState[kVtkStates][3] = {
    {185, 185, 185},   // sin visitar
    {245, 200, 0},     // frontera: descubierto, aún en la cola
    {50, 120, 220},    // cerrado: ya expandido
    {30, 170, 80},     // camino
    {240, 140, 30},    // arista revisada desde un cerrado
    {229, 57, 53}};    // actual: el que se está expandiendo en este paso
/** @brief Nombre de cada `VtkState` para la leyenda. */
inline const char* kVtkStateName[kVtkStates] = {"sin visitar", "frontera", "cerrado", "camino (A*) / arbol (BFS, DFS)",
                                                 "arista revisada", "actual"};
/** @brief Valor de `current` cuando ningún vértice se está expandiendo. */
inline constexpr size_t kVtkNone = static_cast<size_t>(-1);
/** @brief Qué recorrido se dibuja: define el texto de cada paso y cómo se halla el árbol (de quién se llegó a cada vértice). */
enum VtkTree { kNoTree, kBfsTree, kDfsTree };

/** @brief `true` si `i` está en `list`. */
inline bool InVtkList(const VtkPath& list, size_t i) {
    for (size_t k = 0; k < list.size(); ++k)
        if (list[k].getValue() == i) return true;
    return false;
}

/**
 * @brief Pinta vértices y aristas según el estado de la búsqueda (se llama otra vez en cada paso de la animación).
 *
 * Prioridad: camino > actual > cerrado > frontera > sin visitar. La frontera son los vecinos de un cerrado
 * que no se cerraron, más el inicio mientras no se cierre.
 * @param graph Grafo del repo.
 * @param vertexColors Color de cada vértice (una tupla RGB por vértice, en orden de índice).
 * @param edgeColors Color de cada arista, en el mismo orden en que `FillVtkGraph` las agrega.
 * @param path Camino a pintar en verde; vacío = ninguno.
 * @param closed Vértices ya expandidos (azul).
 * @param marks Inicio y fin; el inicio cuenta como frontera.
 * @param current Vértice que se expande en este paso (rojo), o `kVtkNone`.
 * @param parents En BFS y DFS, `parents[k]` = de qué vértice se llegó a `closed[k]`: esas aristas forman el
 *                árbol del recorrido (verde). Vacío en A*.
 */
template <typename Graph>
void PaintVtkGraph(const Graph& graph, vtkUnsignedCharArray* vertexColors, vtkUnsignedCharArray* edgeColors,
                   const VtkPath& path, const VtkPath& closed, const VtkPath& marks, size_t current = kVtkNone,
                   const VtkPath& parents = {}) {
    Vector<VectorAscTraits<bool>> frontier;
    for (size_t i = 0; i < graph.size(); ++i) frontier.push_back(false, i);
    for (size_t k = 0; k < closed.size(); ++k)
        for (const auto& edge : graph.edgesOf(closed[k].getValue()))
            frontier[(size_t)edge.getRef()].value() = true;
    if (marks.size() > 0) frontier[marks[0].getValue()].value() = true;   // el inicio entra a la frontera
    for (size_t i = 0; i < graph.size(); ++i) {
        VtkState st = InVtkList(path, i) ? kOnPath : i == current ? kCurrent : InVtkList(closed, i) ? kClosed
                    : frontier[i].value() ? kFrontier : kUnseen;
        vertexColors->InsertTypedTuple((vtkIdType)i, kVtkState[st]);
    }
    vtkIdType e = 0;
    for (size_t i = 0; i < graph.size(); ++i)
        for (const auto& edge : graph.edgesOf(i)) {
            size_t to = (size_t)edge.getRef();
            if (!graph.directed() && to < i) continue;  // no dirigido: una sola vez (igual que FillVtkGraph)
            bool tree = false;   // ¿es la arista por la que se llegó a un vértice ya visitado?
            for (size_t k = 0; k < closed.size() && k < parents.size(); ++k) {
                size_t child = closed[k].getValue(), parent = parents[k].getValue();
                if ((parent == i && child == to) || (!graph.directed() && parent == to && child == i)) tree = true;
            }
            VtkState st = OnVtkPath(path, i, to, graph.directed()) || tree ? kOnPath
                        : InVtkList(closed, i) || InVtkList(closed, to) ? kExplored : kUnseen;
            edgeColors->InsertTypedTuple(e++, kVtkState[st]);
        }
    vertexColors->Modified();
    edgeColors->Modified();
}

/**
 * @brief Copia vértices y aristas de `graph` a un grafo de VTK, con etiquetas y colores del camino.
 * @param graph Grafo del repo.
 * @param out Grafo de VTK que se llena (dirigido o no).
 * @param path Camino a pintar en verde; vacío = ninguno.
 * @param closed Vértices ya expandidos (azul).
 * @param limits Inicio y fin de la búsqueda (halo); vacío = los extremos de `path`. El inicio cuenta
 *             como frontera mientras no se cierre (así se ve en el primer paso, antes de expandir nada).
 * @param current Vértice que se expande en este paso (rojo), o `kVtkNone`.
 * @param parents Árbol del recorrido (BFS, DFS), alineado con `closed`; vacío en A*.
 * @return `true` si todos los vértices tienen posición (`place`): se dibujan ahí, escalados a un ancho de 2.
 *         Si falta alguna, se dibujan en círculo.
 */
template <typename Graph, typename VtkGraph>
bool FillVtkGraph(const Graph& graph, VtkGraph* out, const VtkPath& path, const VtkPath& closed,
                  const VtkPath& limits = {}, size_t current = kVtkNone, const VtkPath& parents = {}) {
    const VtkPath& marks = limits.size() > 0 ? limits : path;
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

    for (size_t i = 0; i < graph.size(); ++i) {
        out->AddVertex();
        vertexLabels->InsertNextValue(VtkLabel(graph.vertex(i)));
        bool end = marks.size() > 0 && (marks[0].getValue() == i || marks[marks.size() - 1].getValue() == i);
        ends->InsertNextValue(end ? 1 : 0);
    }
    for (size_t i = 0; i < graph.size(); ++i)
        for (const auto& edge : graph.edgesOf(i)) {
            size_t to = (size_t)edge.getRef();
            if (!graph.directed() && to < i) continue;  // no dirigido: una sola vez
            out->AddEdge(i, to);
            edgeLabels->InsertNextValue(VtkLabel(edge.getValue()));
        }
    PaintVtkGraph(graph, vertexColors, edgeColors, path, closed, marks, current, parents);
    out->GetVertexData()->AddArray(vertexLabels);
    out->GetVertexData()->AddArray(ends);
    out->GetEdgeData()->AddArray(edgeLabels);
    out->GetVertexData()->SetScalars(vertexColors);
    out->GetEdgeData()->SetScalars(edgeColors);

    vtkNew<vtkPoints> points;
    double big = 1;
    for (size_t i = 0; i < graph.size(); ++i) {
        typename Graph::Coord x{}, y{};
        if (!graph.position(graph.vertex(i), x, y)) return false;
        points->InsertNextPoint(x, y, 0);
        big = std::max(big, double(std::max(x, y)));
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

/**
 * @brief Texto fijo en la ventana, en (`x`, `y`) píxeles desde abajo a la izquierda; admite varias líneas.
 * @return El actor del texto (para cambiarlo después), o `nullptr` si `text` está vacío.
 */
inline vtkTextActor* AddVtkNote(vtkRenderer* renderer, const std::string& text, int x, int y, int size,
                                const unsigned char* rgb = nullptr) {
    if (text.empty()) return nullptr;
    vtkNew<vtkTextActor> actor;
    actor->SetInput(text.c_str());
    actor->GetTextProperty()->SetFontSize(size);
    if (rgb) actor->GetTextProperty()->SetColor(rgb[0] / 255.0, rgb[1] / 255.0, rgb[2] / 255.0);
    else actor->GetTextProperty()->SetColor(0.1, 0.1, 0.1);
    actor->GetTextProperty()->BoldOn();
    actor->SetDisplayPosition(x, y);
    renderer->AddViewProp(actor);
    return actor;   // el renderer lo mantiene vivo: sirve para cambiar el texto después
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

/**
 * @brief Ubica los vértices (mapa o círculo) y escribe puntos, líneas, colores y etiquetas en `file`.
 * @param g Grafo de VTK ya lleno (`FillVtkGraph`).
 * @param file Archivo `.vtk` de salida.
 * @param directed `true` si es dirigido: agrega puntas de flecha.
 * @param placed `true` si los vértices tienen posición; si no, se ubican en círculo.
 * @param note Si no está vacía, va al archivo como dato de todo el dibujo (`nota`): ParaView la muestra.
 */
inline void WriteVtkGraph(vtkGraph* g, const std::string& file, bool directed, bool placed,
                          const std::string& note = "") {
    vtkNew<vtkGraphLayout> layout;
    layout->SetInputData(g);
    SetVtkLayout(layout, placed);
    vtkNew<vtkGraphToPolyData> toPoly;
    toPoly->SetInputConnection(layout->GetOutputPort());
    toPoly->Update();
    vtkNew<vtkPolyData> poly;
    poly->DeepCopy(toPoly->GetOutput());
    if (directed) AddVtkArrowHeads(poly);
    if (!note.empty()) {
        vtkNew<vtkStringArray> text;
        text->SetName("nota");
        text->InsertNextValue(note);
        poly->GetFieldData()->AddArray(text);
    }
    vtkNew<vtkPolyDataWriter> writer;
    writer->SetFileName(file.c_str());
    writer->SetInputData(poly);
    writer->Write();
}

/** @brief Inicio y fin de una búsqueda: los extremos de `path`, o solo el primer cerrado si no hubo camino. */
inline VtkPath VtkEnds(const VtkPath& path, const VtkPath& closed) {
    VtkPath ends;
    if (path.size() > 0) {
        ends.push_back(path[0].getValue(), 0);
        ends.push_back(path[path.size() - 1].getValue(), 1);
    } else if (closed.size() > 0) {
        ends.push_back(closed[0].getValue(), 0);
    }
    return ends;
}

/** @brief Los primeros `k` vértices de `list` (lo que la búsqueda cerró hasta el paso `k`). */
inline VtkPath VtkFirst(const VtkPath& list, size_t k) {
    VtkPath first;
    for (size_t i = 0; i < k && i < list.size(); ++i) first.push_back(list[i].getValue(), i);
    return first;
}

/**
 * @brief Árbol de un recorrido: de qué vértice se llegó a cada uno de `order` (`kVtkNone` para el inicio).
 *
 * Se deduce del orden de visita: en BFS, el padre es el **primer** visitado con arista hacia el vértice (el
 * que lo sacó de la cola lo descubrió); en DFS es el **último** visitado con arista hacia él (la recursión
 * llega a un vértice desde el más profundo que sigue abierto).
 * @param graph Grafo del repo.
 * @param order Vértices en el orden en que el recorrido los visitó.
 * @param tree `kBfsTree` o `kDfsTree`; con `kNoTree` devuelve una lista vacía.
 */
template <typename Graph>
VtkPath VtkParents(const Graph& graph, const VtkPath& order, VtkTree tree) {
    VtkPath parents;
    if (tree == kNoTree) return parents;
    for (size_t k = 0; k < order.size(); ++k) {
        size_t child = order[k].getValue(), parent = kVtkNone;
        for (size_t j = 0; j < k; ++j) {
            if (tree == kBfsTree && parent != kVtkNone) break;   // BFS: basta el primero
            for (const auto& edge : graph.edgesOf(order[j].getValue()))
                if ((size_t)edge.getRef() == child) parent = order[j].getValue();
        }
        parents.push_back(parent, k);
    }
    return parents;
}

/**
 * @brief Qué pasa en el paso `k` de la búsqueda, por ejemplo `Paso 2 de 6: cierra Ica`.
 * @param graph Grafo del repo (para los nombres).
 * @param closed Vértices cerrados en orden; el paso `k` cierra `closed[k - 1]` (el paso 0 solo parte).
 * @param ends Inicio y fin (de `VtkEnds`).
 * @param k Paso, de 0 a `closed.size()`.
 * @param found `true` si la búsqueda encontró camino.
 * @param parents En BFS y DFS, el árbol del recorrido: el texto dice `visita X (desde P)`; vacío en A* (`cierra X`).
 */
template <typename Graph>
std::string VtkStepNote(const Graph& graph, const VtkPath& closed, const VtkPath& ends, size_t k, bool found,
                        const VtkPath& parents = {}) {
    size_t total = closed.size();
    bool traversal = parents.size() > 0;
    std::string note = "Paso " + std::to_string(k) + " de " + std::to_string(total) + ": ";
    if (k > 0) {
        note += (traversal ? "visita " : "cierra ") + VtkLabel(graph.vertex(closed[k - 1].getValue()));
        if (traversal && parents[k - 1].getValue() != kVtkNone)
            note += " (desde " + VtkLabel(graph.vertex(parents[k - 1].getValue())) + ")";
    }
    else if (ends.size() > 0) note += "empieza en " + VtkLabel(graph.vertex(ends[0].getValue()));
    else note += "todavia no se expande nada";
    if (k == total && total > 0)
        note += traversal ? ", recorrido completo (arbol en verde)" : found ? " (camino en verde)" : " (no hay camino)";
    return note;
}

/**
 * @brief Escribe el `.vtk` de un estado de la búsqueda, con índices de vértices.
 * @param graph Grafo del repo.
 * @param file Archivo `.vtk` de salida.
 * @param path Camino en verde; vacío = ninguno.
 * @param closed Vértices ya expandidos (azul).
 * @param ends Inicio y fin (halo gris).
 * @param current Vértice que se expande en este paso (rojo), o `kVtkNone`.
 * @param note Texto del dibujo (`nota`); vacío = ninguno.
 * @param parents Árbol del recorrido (BFS, DFS), alineado con `closed`; vacío en A*.
 */
template <typename Graph>
void SaveVtkState(const Graph& graph, const std::string& file, const VtkPath& path, const VtkPath& closed,
                  const VtkPath& ends, size_t current, const std::string& note, const VtkPath& parents = {}) {
    if (graph.directed()) {
        vtkNew<vtkMutableDirectedGraph> g;
        bool placed = FillVtkGraph(graph, g.GetPointer(), path, closed, ends, current, parents);
        WriteVtkGraph(g, file, true, placed, note);
    } else {
        vtkNew<vtkMutableUndirectedGraph> g;
        bool placed = FillVtkGraph(graph, g.GetPointer(), path, closed, ends, current, parents);
        WriteVtkGraph(g, file, false, placed, note);
    }
}

/**
 * @brief Guarda `graph` en un archivo `.vtk` (formato legacy) para abrirlo en ParaView.
 *
 * Si es dirigido, cada arista lleva su punta de flecha como dos trazos, así ParaView la muestra sin filtros.
 * @param graph Grafo del repo (`Graph<GraphTraits<V, E, C>>`).
 * @param file Archivo de salida, por ejemplo `grafo.vtk`.
 * @param path Camino a marcar en verde; vacío = ninguno.
 * @param closed Vértices que cerró la búsqueda (azul); sus vecinos sin cerrar son la frontera (amarillo).
 */
template <typename Graph>
void SaveGraphVtk(const Graph& graph, const std::string& file,
                  const Vector<VectorAscTraits<typename Graph::Vertex>>& path = {},
                  const Vector<VectorAscTraits<typename Graph::Vertex>>& closed = {}) {
    VtkPath indexes = VtkPathIndexes(graph, path), done = VtkPathIndexes(graph, closed);
    SaveVtkState(graph, file, indexes, done, VtkEnds(indexes, done), kVtkNone, "");
}

/**
 * @brief Guarda la búsqueda paso a paso: un `.vtk` por cada vértice que cerró, para verla como animación.
 *
 * Escribe `prefix_000.vtk` (solo el inicio, en la frontera), `prefix_001.vtk` (cerró el primero, en rojo), …
 * y el último con el camino en verde. ParaView abre la serie como pasos de tiempo y la reproduce con ▶.
 * Cada archivo lleva su `nota`, por ejemplo `Paso 2 de 6: cierra Ica`.
 * @param graph Grafo del repo.
 * @param prefix Ruta y nombre sin número, por ejemplo `carpeta/astar`.
 * @param path Camino final (se pinta solo en el último paso); su primer y último vértice llevan halo.
 * @param closed Vértices cerrados en el orden en que se expandieron (el `closed` de `aStar`, o el orden de
 *               visita de `bfs`/`dfs`).
 * @param tree `kBfsTree` o `kDfsTree` para un recorrido: se pinta su árbol y el texto dice `visita X (desde P)`.
 * @return Cantidad de archivos escritos (`closed.size() + 1`).
 */
template <typename Graph>
size_t SaveSearchStepsVtk(const Graph& graph, const std::string& prefix,
                          const Vector<VectorAscTraits<typename Graph::Vertex>>& path,
                          const Vector<VectorAscTraits<typename Graph::Vertex>>& closed, VtkTree tree = kNoTree) {
    VtkPath indexes = VtkPathIndexes(graph, path), done = VtkPathIndexes(graph, closed), none;
    VtkPath ends = VtkEnds(indexes, done), parents = VtkParents(graph, done, tree);
    size_t total = done.size();
    for (size_t k = 0; k <= total; ++k) {
        std::string number = std::to_string(k);
        number = std::string(number.size() < 3 ? 3 - number.size() : 0, '0') + number;   // 000, 001, …
        size_t current = k > 0 ? done[k - 1].getValue() : kVtkNone;
        SaveVtkState(graph, prefix + "_" + number + ".vtk", k == total ? indexes : none, VtkFirst(done, k),
                     ends, current, VtkStepNote(graph, done, ends, k, indexes.size() > 0, parents), parents);
    }
    return total + 1;
}

/** @brief Comando de VTK que ejecuta `tick` en cada tic del temporizador de la ventana (anima la búsqueda). */
struct VtkTicker : public vtkCommand {
    static VtkTicker* New() { return new VtkTicker; }   ///< Así lo crea `vtkNew`.
    std::function<void()> tick;                          ///< Lo que se hace en cada tic.
    /** @brief VTK lo llama en cada `TimerEvent`. */
    void Execute(vtkObject*, unsigned long, void*) override { if (tick) tick(); }
};

/**
 * @brief Dibuja `graph` en una ventana, o en `png` si se indica un archivo.
 *
 * Con `stepMs > 0` y en ventana, la búsqueda se reproduce paso a paso: cada `stepMs` milisegundos se cierra
 * un vértice más (rojo = el actual, azul = cerrados, amarillo = frontera) y arriba se lee qué pasó. Al final
 * aparece el camino en verde, se queda unos segundos y vuelve a empezar.
 * @param graph Grafo del repo (`Graph<GraphTraits<V, E, C>>`).
 * @param title Título de la ventana.
 * @param png Archivo de salida; vacío = abrir ventana. El PNG muestra el resultado final.
 * @param path Camino a resaltar en verde (por ejemplo, el de `aStar`); vacío = ninguno.
 * @param closed Vértices que cerró la búsqueda, en orden (azul); sus vecinos sin cerrar son la frontera (amarillo).
 * @param note Texto bajo el título.
 * @param stepMs Milisegundos entre pasos de la animación; 0 = sin animación.
 * @param tree `kBfsTree` o `kDfsTree` si `closed` es el orden de un recorrido: se pinta su árbol en verde.
 */
template <typename Graph>
void DrawGraphVtk(const Graph& graph, const std::string& title, const std::string& png = "",
                  const Vector<VectorAscTraits<typename Graph::Vertex>>& path = {},
                  const Vector<VectorAscTraits<typename Graph::Vertex>>& closed = {}, const std::string& note = "",
                  size_t stepMs = 0, VtkTree tree = kNoTree) {
    VtkPath indexes = VtkPathIndexes(graph, path), done = VtkPathIndexes(graph, closed), none;
    VtkPath ends = VtkEnds(indexes, done), parents = VtkParents(graph, done, tree);
    bool animate = png.empty() && stepMs > 0 && done.size() > 0;
    vtkNew<vtkRenderer> renderer;
    renderer->SetBackground(1.0, 1.0, 1.0);
    vtkSmartPointer<vtkGraph> shown;   // el grafo dibujado: la animación le cambia los colores
    if (graph.directed()) {
        vtkNew<vtkMutableDirectedGraph> g;
        bool placed = animate ? FillVtkGraph(graph, g.GetPointer(), none, none, ends)   // paso 0
                              : FillVtkGraph(graph, g.GetPointer(), indexes, done, ends, kVtkNone, parents);
        BuildVtkScene(renderer, g, true, placed);
        shown = g.GetPointer();
    } else {
        vtkNew<vtkMutableUndirectedGraph> g;
        bool placed = animate ? FillVtkGraph(graph, g.GetPointer(), none, none, ends)
                              : FillVtkGraph(graph, g.GetPointer(), indexes, done, ends, kVtkNone, parents);
        BuildVtkScene(renderer, g, false, placed);
        shown = g.GetPointer();
    }
    renderer->ResetCamera();
    renderer->GetActiveCamera()->Zoom(0.9);
    AddVtkNote(renderer, title, 14, 670, 20);
    AddVtkNote(renderer, note, 14, 645, 14);
    vtkTextActor* stepText = animate ? AddVtkNote(renderer, VtkStepNote(graph, done, ends, 0, indexes.size() > 0, parents),
                                                  14, 618, 16, kVtkState[kCurrent]) : nullptr;
    for (size_t k = 0; k < kVtkStates; ++k)   // leyenda: un renglón por estado, con su color
        AddVtkNote(renderer, kVtkStateName[k], 14, 14 + 20 * (int)(kVtkStates - k), 14, kVtkState[k]);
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

    // Animación: en cada tic se cierra un vértice más; al final se queda unos tics y vuelve a empezar
    vtkNew<VtkTicker> ticker;
    if (animate) {
        auto* vertexColors = vtkUnsignedCharArray::SafeDownCast(shown->GetVertexData()->GetScalars());
        auto* edgeColors   = vtkUnsignedCharArray::SafeDownCast(shown->GetEdgeData()->GetScalars());
        size_t total = done.size(), k = 0, wait = 0;
        ticker->tick = [&]() {
            if (k == total) {
                if (++wait < 4) return;   // el resultado final se queda 4 tics
                wait = 0;
                k = 0;
            } else {
                ++k;
            }
            size_t current = k > 0 ? done[k - 1].getValue() : kVtkNone;
            PaintVtkGraph(graph, vertexColors, edgeColors, k == total ? indexes : none, VtkFirst(done, k), ends,
                          current, parents);
            shown->Modified();
            stepText->SetInput(VtkStepNote(graph, done, ends, k, indexes.size() > 0, parents).c_str());
            window->Render();
        };
        interactor->AddObserver(vtkCommand::TimerEvent, ticker);
        interactor->Initialize();
        interactor->CreateRepeatingTimer((unsigned long)stepMs);
    }
    interactor->Start();
}

#endif // __VTK_GRAPH_H__
