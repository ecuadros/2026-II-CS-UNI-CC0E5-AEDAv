"""Abre el grafo con A* en ParaView: vista de arriba, ciudades, nombres, km y halo en inicio y fin.

Sin nada abre el resultado final (carpeta/graph_string.vtk). Con GRAFO_VTK="carpeta/astar_*.vtk" (o bfs_*, dfs_*)
abre la búsqueda paso a paso: un archivo por ciudad; ▶ (Play) la reproduce y arriba se lee qué pasó en cada paso.

Ventana:   paraview --no-mpi --script=scripts/paraview_grafo.py
Imagen:    pvpython --no-mpi --force-offscreen-rendering scripts/paraview_grafo.py salida.png
           (con la serie guarda una imagen por paso: salida_000.png, salida_001.png, ...)
"""
import glob
import os
import sys
from paraview import servermanager
from paraview.simple import *

files = sorted(glob.glob(os.environ.get("GRAFO_VTK", "carpeta/graph_string.vtk")))
if not files:
    sys.exit("no hay archivos: corre primero ./vtk_main --vtk carpeta")
steps = len(files) > 1                    # serie: un archivo por paso de A*
data = LegacyVTKReader(FileNames=files)
view = GetActiveViewOrCreate("RenderView")

roads = Show(data, view)                  # aristas: naranja = camino de A*
ColorBy(roads, ("CELLS", "color"))
roads.MapScalars = 0
roads.LineWidth = 4
roads.SetScalarBarVisibility(view, False)

cities = Glyph(Input=data, GlyphType="Sphere")   # una esfera por ciudad, con el color del archivo
cities.ScaleArray = ["POINTS", "No scale array"]
cities.ScaleFactor = 0.09
cities.GlyphMode = "All Points"
dots = Show(cities, view)
ColorBy(dots, ("POINTS", "color"))
dots.MapScalars = 0
dots.SetScalarBarVisibility(view, False)

# nombres: un texto 3D sobre cada ciudad
mesh = servermanager.Fetch(data)
names = mesh.GetPointData().GetAbstractArray("vertice")
ends = mesh.GetPointData().GetArray("extremo")   # 1 = inicio o fin: halo gris
for i in range(ends.GetNumberOfTuples()):
    if ends.GetValue(i):
        halo = Show(Sphere(Center=mesh.GetPoint(i), Radius=0.085, ThetaResolution=24, PhiResolution=24), view)
        halo.AmbientColor = halo.DiffuseColor = [0.45, 0.45, 0.45]
        halo.Opacity = 0.45
for i in range(names.GetNumberOfValues()):
    x, y, _ = mesh.GetPoint(i)
    text = Show(a3DText(Text=names.GetValue(i)), view)
    text.Scale = [0.07, 0.07, 0.07]
    text.Translation = [x + 0.06, y + 0.04, 0.01]
    text.AmbientColor = text.DiffuseColor = [0.1, 0.1, 0.1]

# km de cada arista, en rojo a la mitad del tramo
km = mesh.GetCellData().GetAbstractArray("arista")
for c in range(mesh.GetNumberOfCells()):
    cell = mesh.GetCell(c)
    a = mesh.GetPoint(cell.GetPointId(0))
    b = mesh.GetPoint(cell.GetPointId(cell.GetNumberOfPoints() - 1))
    text = Show(a3DText(Text=km.GetValue(c)), view)
    text.Scale = [0.05, 0.05, 0.05]
    text.Translation = [(a[0] + b[0]) / 2 + 0.02, (a[1] + b[1]) / 2, 0.01]
    text.AmbientColor = text.DiffuseColor = [0.75, 0.1, 0.1]

# leyenda de colores (los del archivo)
legend = Show(Text(Text="verde: camino (A*) o arbol (BFS, DFS) · rojo: actual · azul: cerrada\n"
                        "amarillo: frontera · "
                        "gris: sin ver · naranja: carretera revisada\n"
                        "halo gris: inicio y fin"), view)
legend.WindowLocation = "Lower Left Corner"
legend.FontSize = 7
legend.Color = [0.2, 0.2, 0.2]

if steps:                                 # qué pasó en cada paso: la "nota" que trae cada archivo
    caption = PythonAnnotation(Input=data)
    caption.ArrayAssociation = "Field Data"
    caption.Expression = "nota.GetValue(0)"
    note = Show(caption, view)
    note.WindowLocation = "Upper Center"
    note.FontSize = 10
    note.Color = [0.1, 0.1, 0.1]
    scene = GetAnimationScene()
    scene.UpdateAnimationUsingDataTimeSteps()
    scene.PlayMode = "Snap To TimeSteps"  # ▶ avanza de paso en paso

view.UseColorPaletteForBackground = 0
view.Background = [1, 1, 1]
view.OrientationAxesVisibility = 0
view.InteractionMode = "2D"               # vista de arriba: el mapa
view.ResetCamera()
Render()
if len(sys.argv) > 1:
    if not steps:
        SaveScreenshot(sys.argv[1], view, ImageResolution=[1200, 1000])
    else:                                 # una imagen por paso: salida_000.png, salida_001.png, ...
        base, ext = os.path.splitext(sys.argv[1])
        for k, t in enumerate(data.TimestepValues):
            view.ViewTime = t
            Render()
            SaveScreenshot("%s_%03d%s" % (base, k, ext), view, ImageResolution=[1200, 1000])
