// cubo_vtk.cpp — Dibuja un cubo con VTK en Linux (C++).
//
// Compilar (ver CMakeLists.txt):
//   cmake -S vtk_cubo -B vtk_cubo/build
//   cmake --build vtk_cubo/build
//
// Uso:
//   ./vtk_cubo/build/cubo_vtk                     // ventana interactiva
//   ./vtk_cubo/build/cubo_vtk --screenshot cubo.png  // guarda PNG y sale
//                                                      // (offscreen si no hay DISPLAY)

#include <cstdlib>
#include <iostream>
#include <string>

#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkCubeSource.h>
#include <vtkPNGWriter.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkSmartPointer.h>
#include <vtkWindowToImageFilter.h>

int main(int argc, char* argv[]) {
    bool screenshot = false;
    std::string screenshotFile = "cubo.png";

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--screenshot") {
            screenshot = true;
            if (i + 1 < argc) {
                screenshotFile = argv[++i];
            }
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "Uso: cubo_vtk [--screenshot archivo.png]\n";
            return 0;
        } else {
            std::cerr << "Argumento desconocido: " << arg << "\n";
            std::cerr << "Uso: cubo_vtk [--screenshot archivo.png]\n";
            return 1;
        }
    }

    // 1) Fuente geométrica: un cubo centrado en el origen, de lado 1.
    auto cube = vtkSmartPointer<vtkCubeSource>::New();
    cube->SetCenter(0.0, 0.0, 0.0);
    cube->SetXLength(1.0);
    cube->SetYLength(1.0);
    cube->SetZLength(1.0);
    cube->Update();

    // 2) Mapea la geometría a datos renderizables.
    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(cube->GetOutputPort());

    // 3) Actor: cómo se dibuja el cubo (color, aristas).
    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->GetProperty()->SetColor(0.27, 0.51, 0.71); // azul acero
    actor->GetProperty()->SetEdgeColor(0.0, 0.0, 0.0);
    actor->GetProperty()->SetEdgeVisibility(true);
    actor->GetProperty()->SetLineWidth(2.0);

    // 4) Escena: renderer + ventana.
    auto renderer = vtkSmartPointer<vtkRenderer>::New();
    renderer->AddActor(actor);
    renderer->SetBackground(1.0, 1.0, 1.0); // fondo blanco
    renderer->ResetCamera();
    // Vista oblicua para apreciar las 3 caras del cubo.
    auto camera = renderer->GetActiveCamera();
    camera->SetPosition(2.5, 2.5, 2.5);
    camera->SetFocalPoint(0.0, 0.0, 0.0);
    renderer->ResetCameraClippingRange();

    auto renderWindow = vtkSmartPointer<vtkRenderWindow>::New();
    renderWindow->AddRenderer(renderer);
    renderWindow->SetSize(800, 600);
    renderWindow->SetWindowName("Cubo VTK");

    if (screenshot) {
        // Renderiza una vez y guarda un PNG. Sin pantalla grafica
        // (DISPLAY/WAYLAND_DISPLAY vacios) usa render offscreen (EGL/OSMesa).
        if (!std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY")) {
            renderWindow->SetOffScreenRendering(1);
        }
        renderWindow->Render();

        auto filter = vtkSmartPointer<vtkWindowToImageFilter>::New();
        filter->SetInput(renderWindow);
        filter->SetInputBufferTypeToRGB();
        filter->ReadFrontBufferOff();
        filter->Update();

        auto writer = vtkSmartPointer<vtkPNGWriter>::New();
        writer->SetFileName(screenshotFile.c_str());
        writer->SetInputConnection(filter->GetOutputPort());
        writer->Write();

        std::cout << "Captura guardada en: " << screenshotFile << "\n";
        return 0;
    }

    // 5) Interactor: permite girar/zoom con el ratón hasta cerrar la ventana.
    auto interactor = vtkSmartPointer<vtkRenderWindowInteractor>::New();
    interactor->SetRenderWindow(renderWindow);
    interactor->Start();

    return 0;
}
