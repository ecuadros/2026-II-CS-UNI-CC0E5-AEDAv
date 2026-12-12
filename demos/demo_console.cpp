/**
 * @file demo_console.cpp
 * @ingroup demos
 * @brief Consola: gotoxy y punteros a funciones.
 */

#include "demo_utils.h"

void DemoGotoxy() {
    cout << "========================================\n";
    PrintColored(cout, "Demo Gotoxy (Coordenadas directas sin Canvas2D)", Color::Yellow);
    cout << "========================================\n\n";

    const TX box_x = 3;
    const TX box_y = 1;
    const TX box_w = 22;
    const TX box_h = 7;
    const TX word_x = 6;
    const TX word_y = 3;
    const std::string word = "hola";

    const TX total_h = box_y + box_h + 1;
    gotoxy_origin(cout, total_h);

    // Regla de coordenadas X (arriba) e Y (izquierda) para verificar visualmente
    for (TX x = box_x; x < box_x + box_w; ++x) {
        gotoxy(x, 0);
        cout << styled(x % 10).dim();
    }
    for (TX y = box_y; y < box_y + box_h; ++y) {
        gotoxy(0, y);
        cout << styled(y).dim();
    }

    // Dibujar bordes de la caja directamente con gotoxy
    gotoxy(box_x, box_y);
    cout << "┌";
    for (TX x = box_x + 1; x < box_x + box_w - 1; ++x) cout << "─";
    cout << "┐";

    for (TX y = box_y + 1; y < box_y + box_h - 1; ++y) {
        gotoxy(box_x, y);
        cout << "│";
        gotoxy(box_x + box_w - 1, y);
        cout << "│";
    }

    gotoxy(box_x, box_y + box_h - 1);
    cout << "└";
    for (TX x = box_x + 1; x < box_x + box_w - 1; ++x) cout << "─";
    cout << "┘";

    // Imprimir "hola" en una coordenada explícita (no centrada) dentro de la caja
    gotoxy(word_x, word_y);
    cout << styled(word).bright_green().bold();

    // Posicionar cursor debajo de la caja e informar la coordenada exacta
    gotoxy(0, total_h);
    cout << "Palabra '" << word << "' impresa con gotoxy(" << word_x << ", " << word_y << ")"
         << " dentro de la caja [" << box_x << ".." << (box_x + box_w - 1)
         << ", " << box_y << ".." << (box_y + box_h - 1) << "].\n\n";
}

int suma(int a, int b)           {    return a+b;    }   ///< a + b.
int resta(int a, int b)          {    return a-b;    }   ///< a - b.
int multiplicacion(int a, int b) {    return a*b;    }   ///< a * b.
int division(int a, int b)       {    return a/b;    }   ///< a / b (entera).

void DemoPointersToFunctions(){
    cout << "\n";
    PrintColored(cout, "Pruebas para Punteros a Funciones", Color::Yellow);
    int (*pFunc1)(int,int) = &suma;
    int x = 5, y = 10;
    cout << "Suma(1) de " << x << " y " << y << " es: " << pFunc1(x,y) << endl;

    auto pFunc2 = &suma;
    cout << "Suma de " << x << " y " << y << " es: " << pFunc2(x,y) << endl;

    int ope;
    cout << "Ingrese operacion a realizar (0: suma, 1: resta, 2: multiplicacion, 3: division): ";
    cin >> ope;
    switch(ope){
        case 0: pFunc1 = &suma;           break;
        case 1: pFunc1 = &resta;          break;
        case 2: pFunc1 = &multiplicacion; break;
        case 3: pFunc1 = &division;       break;
        default: cout << "Operacion invalida" << endl; return;
    }
    cout << "Suma (switch) de " << x << " y " << y << " es: " << pFunc1(x,y) << endl;

    int (*vpf[4])(int,int) = {&suma, &resta, &multiplicacion, &division};
    cout << "Ingrese operacion a realizar (0: suma, 1: resta, 2: multiplicacion, 3: division): ";
    cin >> ope;
    int rpta = (*vpf[ope])(x,y);
    cout << "Suma (vpf): " << rpta << endl;

    using FuncPtr = int(*)(int,int);
    map<int, FuncPtr> m1 = {
        {0, &suma},
        {5, &resta},
        {8, &multiplicacion},
        {9, &division}
    };
    cout << "Ingrese operacion a realizar (0: suma, 5: resta, 8: multiplicacion, 9: division): ";
    cin >> ope;
    rpta = m1[ope](x,y);
    cout << "Suma (map): " << rpta << endl;

    enum OPE_TYPE {
        SUMA = 0,
        RESTA = 1,
        MULTIPLICACION = 2,
        DIVISION = 3
    };
    map<OPE_TYPE, FuncPtr> m2 = {
        {OPE_TYPE::SUMA, &suma},
        {OPE_TYPE::RESTA, &resta},
        {OPE_TYPE::MULTIPLICACION, &multiplicacion},
        {OPE_TYPE::DIVISION, &division}
    };
    cout << "Ingrese operacion a realizar (" << OPE_TYPE::SUMA << ": suma, " << OPE_TYPE::RESTA << ": resta, " << OPE_TYPE::MULTIPLICACION << ": multiplicacion, " << OPE_TYPE::DIVISION << ": division): ";
    cin >> ope;
    rpta = m2[static_cast<OPE_TYPE>(ope)](x,y);
    cout << "Suma (map con enum): " << rpta << endl;
}
