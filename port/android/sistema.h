// Lo que comparten las partes de Android: lo de util.h y el puente con Java (java/app/bisagra/Puente.java). El juego corre
// en el hilo de SDL, que aquí es «el principal»; la interfaz, en el de Android. Ninguno espera al otro: Java manda órdenes
// que se atienden en tareas(), y C++ le pasa el estado.
#pragma once
#include "../util.h"
#include <jni.h>

std::string casa();                                         // la carpeta privada de la app
void tareas();                                              // lo pendiente del hilo principal: en cada vuelta
void memoria_rom(const std::string& rom);                   // la copia del cartucho, respaldada por su archivo

// Java: los métodos estáticos de Puente
JNIEnv* jni();
void java(const char* metodo);
void java(const char* metodo, const std::string& a);
void java(const char* metodo, const std::string& a, const std::string& b);
std::string java_dato(const char* metodo);                  // uno que devuelve un texto

// Un aviso: cuál de los botones (desde 0), o -1. Mientras espera siguen las tareas. icono: 32 x 32 RGBA, o vacío.
int aviso(const std::string& titulo, const std::string& texto, const std::vector<std::string>& botones = {"Aceptar"}, const std::vector<uint8_t>& icono = {});
// Una pregunta a Java que tarda (elegir un archivo): el texto con el que contesta; vacío si no.
std::string pregunta(const char* metodo, const std::string& a = "");
extern bool g_cerrando;                                     // Android está cerrando la app

void orden(const std::string& que, const std::string& dato);        // lo que pide la interfaz (ui.cpp)
bool ordenes_actualizar(const std::string& que, const std::string& dato);
Json act_json();                                            // para Ajustes
void inter_orden(const std::string& que, const std::string& dato);  // la ventana de intercambio (intercambio.cpp)
