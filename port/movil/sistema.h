// Lo que comparten Android y el iPad: lo de util.h y el puente con su interfaz, que en Android es Java
// (android/java/app/bisagra/Puente.java) y en el iPad, UIKit (ios/). En Android el juego corre en el hilo de SDL, que aquí
// es «el principal», y la interfaz en otro; en el iPad los dos van en el mismo. Ninguno espera al otro: la interfaz manda
// órdenes que se atienden en tareas(), y C++ le pasa el estado.
#pragma once
#include "../util.h"
#ifdef __ANDROID__
#include <jni.h>
JNIEnv* jni();
#endif

std::string casa();                                         // la carpeta privada de la app
void tareas();                                              // lo pendiente del hilo principal: en cada vuelta
void memoria_rom(const std::string& rom);                   // la copia del cartucho, respaldada por su archivo

// La interfaz: los métodos estáticos de Puente, y sus iguales de ios/sistema.mm
void java(const char* metodo);
void java(const char* metodo, const std::string& a);
void java(const char* metodo, const std::string& a, const std::string& b);
std::string java_dato(const char* metodo);                  // uno que devuelve un texto

// Un aviso: cuál de los botones (desde 0), o -1. Mientras espera siguen las tareas. icono: 32 x 32 RGBA, o vacío.
int aviso(const std::string& titulo, const std::string& texto, const std::vector<std::string>& botones = {"Aceptar"}, const std::vector<uint8_t>& icono = {});
// Una pregunta a la interfaz que tarda (elegir un archivo): el texto con el que contesta; vacío si no.
std::string pregunta(const char* metodo, const std::string& a = "");
extern bool g_cerrando;                                     // el sistema está cerrando la app
int pide();                                                 // por dentro: el número de una pregunta, su respuesta (desde cualquier hilo) y la espera
void dicho(int id, int v, const std::string& s);
bool espera(int id, std::pair<int, std::string>& r);

void orden(const std::string& que, const std::string& dato);        // lo que pide la interfaz (ui.cpp)
bool ordenes_actualizar(const std::string& que, const std::string& dato);
Json act_json();                                            // para Ajustes
void inter_orden(const std::string& que, const std::string& dato);  // la ventana de intercambio (intercambio.cpp)
