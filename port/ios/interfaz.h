// La interfaz del iPad (interfaz.mm), para sistema.mm. Todo en el hilo principal.
#pragma once
#import <UIKit/UIKit.h>
#include "../movil/sistema.h"
static inline NSString* ns(const std::string& s) { return [[NSString alloc] initWithBytes:s.data() length:s.size() encoding:NSUTF8StringEncoding] ?: @""; }
void manda(NSString* que, NSString* dato = @"");            // una orden al juego
UIViewController* encima();                                 // desde donde presentar algo
UIImage* icono_rgba(NSData* d);                             // 32 x 32
void ver_bienvenida(NSString* why, void (^elige)(void));
void ver_copiando(double v);
void ver_espera();
void ver_juego();                                           // fuera los paneles: se ve el juego, con sus mandos
void ver_estado(NSDictionary* o);
void ver_panel(NSString* que);
void ver_cambio(bool si);
void ver_trato(NSDictionary* o);
void ver_caja(NSDictionary* o);
#if TARGET_OS_SIMULATOR
void pruebas();                                             // BISAGRA_TOCA: un archivo con lo que hay que tocar
#endif
