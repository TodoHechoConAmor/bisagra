// La instalación en Windows, por usuario y sin permisos de administrador: %LOCALAPPDATA%\Programs\Bisagra, un acceso directo
// en el menú Inicio (y en el escritorio) y su línea en Configuración > Aplicaciones.
#pragma once
#include "win.h"
std::string programas();                                    // la carpeta en la que se instala
HANDLE lanza(const std::string& exe, const std::vector<std::string>& args, const std::string& en);     // null: no ha podido
bool instalado_apunta(const std::string& version, bool escritorio);
void instalado_refresca(const std::string& version);        // si está apuntada otra, tras actualizarse
int  desinstala(int argc, char** argv);                     // --desinstala
