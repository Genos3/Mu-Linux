#pragma once

namespace Platform {
using GLProc = void (*)();
using GLResolver = GLProc (*)(const char*);
// DESVIACION: funciones modernas para el renderer; requiere contexto actual.
// No modifica matrices, texturas, blend ni ningún otro estado de dibujo.
bool LoadGL43(GLResolver resolver);
void ResetGL43();
bool GL43Ready();
const char* GL43Error();
}
