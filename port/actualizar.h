// El juego que elige cada persona (juego.mm) y las actualizaciones de la aplicación (actualizar.mm).
#pragma once
#include <string>
// La ruta del .nds: el guardado, el que lleve la app (copia personal) o el que se elija ahora. Vacía: ha dicho que no.
std::string juego_find();
// La traducción del juego a código de este Mac (preparar.mm). La primera vez se hace aquí, a partir del .nds, y queda
// guardada; false: la persona ha preferido salir. La siguiente vez sigue por donde iba.
bool preparar(const std::string& rom);
bool traduccion_load(const char* path);

enum ActEstado { ActSinEnlace, ActNada, ActMirando, ActAlDia, ActHay, ActBajando, ActPoniendo, ActError };
void act_start();                               // al arrancar: carga lo guardado y mira si hay versión nueva
void act_alive();                               // el arranque ha ido bien: quien nos puso ya no vuelve atrás
void act_poll();                                // en cada vuelta: el aviso, cuando toca
#ifdef _WIN32
int act_cambia(int argc, char** argv);          // el proceso aparte que cambia una versión por otra
ActEstado act_state();
std::string act_version(), act_text(), act_notes(), act_link();
bool act_set_link(const std::string& s);
bool act_auto();
void act_set_auto(bool on);
void act_check(bool asked);
void act_install();
extern void (*g_act_changed)();
#endif
#ifdef __OBJC__
#import <Foundation/Foundation.h>
ActEstado act_state();
NSString* act_version();                        // la de esta app
NSString* act_text();                           // cómo va
NSString* act_notes();                          // las novedades de la que hay
NSString* act_link();
bool act_set_link(NSString* s);                 // false: no es un enlace válido
bool act_auto();
void act_set_auto(bool on);
void act_check(bool asked);                     // asked: lo ha pedido la persona
void act_install();
extern void (^g_act_changed)(void);             // para repintar Ajustes
#endif
