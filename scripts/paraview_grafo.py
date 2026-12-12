"""Abre carpeta/graph_string.vtk (A*: camino en verde, inicio y fin con halo) en ParaView: vista de arriba, ciudades y nombres.

Ventana:  paraview --no-mpi --script=scripts/paraview_grafo.py
Imagen:   pvpython --no-mpi --force-offscreen-rendering scripts/paraview_grafo.py salida.png
"""
import sys
from paraview import servermanager
from paraview.simple import *

data = LegacyVTKReader(FileNames=["carpeta/graph_string.vtk"])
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

view.UseColorPaletteForBackground = 0
view.Background = [1, 1, 1]
view.OrientationAxesVisibility = 0
view.InteractionMode = "2D"               # vista de arriba: el mapa
view.ResetCamera()
Render()
if len(sys.argv) > 1:
    SaveScreenshot(sys.argv[1], view, ImageResolution=[1200, 1000])
