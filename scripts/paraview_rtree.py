"""Abre un R-Tree exportado por vtk_main en ParaView con los colores del archivo, fondo blanco y z hacia arriba.

Archivo:  variable RTREE_VTK (por defecto carpeta/rtree_3d.vtk; los cubos: carpeta/rtree_cubos.vtk)
Ventana:  paraview --no-mpi --script=scripts/paraview_rtree.py
Imagen:   pvpython --no-mpi --force-offscreen-rendering scripts/paraview_rtree.py salida.png
"""
import os
import sys
from paraview.simple import *

data = LegacyVTKReader(FileNames=[os.environ.get("RTREE_VTK", "carpeta/rtree_3d.vtk")])
view = GetActiveViewOrCreate("RenderView")
display = Show(data, view)
ColorBy(display, ("CELLS", "color"))
display.MapScalars = 0                    # usar el RGB del archivo, no una paleta
display.LineWidth = 2.5
HideScalarBarIfNotNeeded(GetColorTransferFunction("color"), view)
display.SetScalarBarVisibility(view, False)
view.UseColorPaletteForBackground = 0
view.Background = [1, 1, 1]
view.OrientationAxesVisibility = 0
# z hacia arriba, mirando desde el suroeste y desde arriba
b = data.GetDataInformation().GetBounds()
c = [(b[0] + b[1]) / 2, (b[2] + b[3]) / 2, (b[4] + b[5]) / 2]
d = max(b[1] - b[0], b[3] - b[2])
view.CameraFocalPoint = c
view.CameraPosition = [c[0] - 0.8 * d, c[1] - 1.5 * d, c[2] + 1.1 * d]
view.CameraViewUp = [0, 0, 1]
view.ResetCamera()
Render()
if len(sys.argv) > 1:
    SaveScreenshot(sys.argv[1], view, ImageResolution=[1400, 1000])
