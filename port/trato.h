// El trato entre dos jugadores: mensajes cifrados con la clave que sale del código, a través de un buzón público (ntfy).
//
// Acuerdo: cada oferta lleva un número. «Acepto» vale para una pareja concreta de ofertas y no se retira: quien acepta
// no cambia de oferta hasta que el otro acepta la misma pareja (hecho), cambia la suya o se va (nunca la aceptará), o
// pasan 10 minutos. El plazo se mide con la hora del servidor en los dos mensajes, así que los dos lados deciden lo
// mismo, lleguen como lleguen. Lo pendiente se apunta en el disco antes de aceptar, y se resuelve al volver a abrir.
#import <Foundation/Foundation.h>
#include "cajas.h"

typedef NS_ENUM(int, TratoFase) { TratoBusca, TratoJuntos, TratoAceptado, TratoHecho, TratoFin };

@interface Trato : NSObject
@property(readonly) NSString* code;
@property(readonly) TratoFase fase;                 // Busca: esperando al otro; Aceptado: falta el otro; Fin: roto
@property(readonly) NSString *peerName, *error;     // error: por qué acabó
@property(readonly) bool online, resumed, peerLeft;
@property(readonly) const Pk *mine, *theirs;        // las ofertas en vigor, o null
@property(copy) void (^changed)(void);              // siempre en el hilo principal
+ (NSString*)newCode;
+ (NSString*)cleanCode:(NSString*)s;                // nil: no tiene la forma de un código
+ (Trato*)pendingIn:(NSString*)dir;                 // el que quedó a medias, si lo hay
- (instancetype)initWithCode:(NSString*)code name:(NSString*)name game:(NSString*)game dir:(NSString*)dir;
- (void)start;
- (void)offer:(const Pk&)pk;
- (bool)accept:(NSString*)pair;                     // la pareja que se le enseñó al jugador
- (NSString*)pair;                                  // nil si falta una oferta
- (void)settled;                                    // la partida ya está escrita: borra lo pendiente
- (void)close;                                      // avisa al otro y para
- (void)drop;                                       // para sin avisar (lo pendiente se queda en el disco)
@end
