/**
 * @file vtk_exporter.h
 * @ingroup utilities
 * @brief Exportadores Legacy ASCII VTK v3.0 desacoplados para `BaseGraph` y `BaseRTree`.
 */

#ifndef __VTK_EXPORTER_H__
#define __VTK_EXPORTER_H__

#include <cstddef>
#include <fstream>
#include <iomanip>
#include <locale>
#include <string>
#include <type_traits>
#include <vector>

namespace utilities {

/**
 * @brief Exporta un grafo 3D (`BaseGraph`) en formato Legacy ASCII VTK v3.0 (`DATASET POLYDATA`).
 * @tparam GraphType Tipo del grafo con `with_lock`, `vertexCount`, `edgeCount`, `vertexAt` e `IsDirected`.
 * @param graph Grafo origen.
 * @param filename Ruta del archivo `.vtk` destino.
 * @param pathIndices Secuencia opcional de indices de vertice del camino A* a resaltar.
 * @return `true` si el archivo se escribio correctamente.
 */
template <typename GraphType>
bool ExportGraphVTK(const GraphType& graph,
                    const std::string& filename,
                    const std::vector<size_t>& pathIndices = {}) {
    std::ofstream os(filename);
    if (!os.is_open()) return false;
    os.imbue(std::locale::classic());
    os << std::setprecision(9);

    graph.with_lock([&]() {
        const size_t nVerts = graph.vertexCount();
        const size_t nEdges = graph.edgeCount();

        auto isEdgeInPath = [&](size_t u, size_t v) -> int {
            if (pathIndices.size() < 2) return 0;
            for (size_t i = 0; i + 1 < pathIndices.size(); ++i) {
                const size_t a = pathIndices[i];
                const size_t b = pathIndices[i + 1];
                if (a == u && b == v) return 1;
                if constexpr (!GraphType::IsDirected) {
                    if (a == v && b == u) return 1;
                }
            }
            return 0;
        };

        os << "# vtk DataFile Version 3.0\n";
        os << "AEDAv Weighted 3D Graph\n";
        os << "ASCII\n";
        os << "DATASET POLYDATA\n";
        os << "POINTS " << nVerts << " double\n";
        for (size_t i = 0; i < nVerts; ++i) {
            const auto& v = graph.vertexAt(i);
            os << v.x << " " << v.y << " " << v.z << "\n";
        }

        struct VtkEdge { size_t u; size_t v; double w; int inPath; };
        std::vector<VtkEdge> outEdges;
        if (nEdges > 0) {
            outEdges.reserve(nEdges);
            for (size_t u = 0; u < nVerts; ++u) {
                const auto& vert = graph.vertexAt(u);
                for (const auto& e : vert.edges) {
                    if constexpr (!GraphType::IsDirected) {
                        if (u > e.to) continue;
                    }
                    outEdges.push_back(VtkEdge{u, e.to, e.weight, isEdgeInPath(u, e.to)});
                }
            }

            os << "LINES " << outEdges.size() << " " << (3 * outEdges.size()) << "\n";
            for (const auto& e : outEdges) {
                os << "2 " << e.u << " " << e.v << "\n";
            }
        }

        if (nVerts > 0) {
            using VertexValueType = std::remove_cvref_t<decltype(graph.vertexAt(0).node.getValue())>;
            std::vector<int> vertexPathState(nVerts, 0);
            for (size_t idx : pathIndices) {
                if (idx < nVerts) vertexPathState[idx] = 1;
            }
            if (!pathIndices.empty()) {
                if (pathIndices.front() < nVerts) vertexPathState[pathIndices.front()] = 2;
                if (pathIndices.back() < nVerts) vertexPathState[pathIndices.back()] = 2;
            }

            os << "POINT_DATA " << nVerts << "\n";
            os << "SCALARS vertex_id int 1\n";
            os << "LOOKUP_TABLE default\n";
            for (size_t i = 0; i < nVerts; ++i) {
                os << i << "\n";
            }

            os << "SCALARS vertex_ref double 1\n";
            os << "LOOKUP_TABLE default\n";
            for (size_t i = 0; i < nVerts; ++i) {
                os << static_cast<double>(graph.vertexAt(i).node.getRef()) << "\n";
            }

            if constexpr (std::is_arithmetic_v<VertexValueType>) {
                os << "SCALARS vertex_value double 1\n";
                os << "LOOKUP_TABLE default\n";
                for (size_t i = 0; i < nVerts; ++i) {
                    os << static_cast<double>(graph.vertexAt(i).node.getValue()) << "\n";
                }
            }

            os << "SCALARS vertex_degree int 1\n";
            os << "LOOKUP_TABLE default\n";
            for (size_t i = 0; i < nVerts; ++i) {
                os << graph.vertexAt(i).edges.size() << "\n";
            }

            os << "SCALARS in_path_vertex int 1\n";
            os << "LOOKUP_TABLE default\n";
            for (size_t i = 0; i < nVerts; ++i) {
                os << vertexPathState[i] << "\n";
            }
        }

        if (!outEdges.empty()) {
            os << "CELL_DATA " << outEdges.size() << "\n";
            os << "SCALARS edge_weight double 1\n";
            os << "LOOKUP_TABLE default\n";
            for (const auto& e : outEdges) os << e.w << "\n";

            os << "SCALARS in_path int 1\n";
            os << "LOOKUP_TABLE default\n";
            for (const auto& e : outEdges) os << e.inPath << "\n";
        }
    });

    return static_cast<bool>(os);
}

/**
 * @brief Exporta la jerarquia 3D de un R-Tree (`BaseRTree`) en Legacy ASCII VTK v3.0 (`UNSTRUCTURED_GRID` con `VTK_VOXEL`).
 * @tparam RTreeType Tipo del R-Tree con `with_lock` y `GetRoot()`.
 * @param rtree R-Tree origen.
 * @param filename Ruta del archivo `.vtk` destino.
 * @return `true` si el archivo se escribio correctamente.
 */
template <typename RTreeType>
bool ExportRTreeVTK(const RTreeType& rtree, const std::string& filename) {
    std::ofstream os(filename);
    if (!os.is_open()) return false;
    os.imbue(std::locale::classic());
    os << std::setprecision(9);

    rtree.with_lock([&]() {
        using RNodePtr = decltype(rtree.GetRoot());
        struct VoxelRecord {
            decltype(rtree.GetRoot()->m_mbr) box;
            int level;
            int isLeaf;
        };
        std::vector<VoxelRecord> voxels;

        auto collect = [&](auto& self, RNodePtr node, int level) -> void {
            if (!node) return;
            voxels.push_back(VoxelRecord{node->m_mbr, level, node->m_isLeaf ? 1 : 0});
            if (node->m_isLeaf) {
                for (size_t i = 0; i < node->m_count; ++i) {
                    voxels.push_back(VoxelRecord{node->m_entries[i].getValue(), level + 1, 2});
                }
            } else {
                for (size_t i = 0; i < node->m_count; ++i) {
                    self(self, node->m_children[i], level + 1);
                }
            }
        };
        collect(collect, rtree.GetRoot(), 0);

        const size_t numCells  = voxels.size();
        const size_t numPoints = numCells * 8;

        os << "# vtk DataFile Version 3.0\n";
        os << "AEDAv 3D R-Tree Hierarchy\n";
        os << "ASCII\n";
        os << "DATASET UNSTRUCTURED_GRID\n";
        os << "POINTS " << numPoints << " double\n";

        for (const auto& v : voxels) {
            const auto& b = v.box;
            os << b.minX << " " << b.minY << " " << b.minZ << "\n";
            os << b.maxX << " " << b.minY << " " << b.minZ << "\n";
            os << b.minX << " " << b.maxY << " " << b.minZ << "\n";
            os << b.maxX << " " << b.maxY << " " << b.minZ << "\n";
            os << b.minX << " " << b.minY << " " << b.maxZ << "\n";
            os << b.maxX << " " << b.minY << " " << b.maxZ << "\n";
            os << b.minX << " " << b.maxY << " " << b.maxZ << "\n";
            os << b.maxX << " " << b.maxY << " " << b.maxZ << "\n";
        }

        os << "CELLS " << numCells << " " << (numCells * 9) << "\n";
        for (size_t i = 0; i < numCells; ++i) {
            const size_t base = i * 8;
            os << "8";
            for (size_t k = 0; k < 8; ++k) os << " " << (base + k);
            os << "\n";
        }

        os << "CELL_TYPES " << numCells << "\n";
        for (size_t i = 0; i < numCells; ++i) os << "11\n";

        if (numCells > 0) {
            os << "CELL_DATA " << numCells << "\n";
            os << "SCALARS tree_level int 1\n";
            os << "LOOKUP_TABLE default\n";
            for (const auto& v : voxels) os << v.level << "\n";

            os << "SCALARS is_leaf int 1\n";
            os << "LOOKUP_TABLE default\n";
            for (const auto& v : voxels) os << v.isLeaf << "\n";
        }
    });

    return static_cast<bool>(os);
}

}

#endif
