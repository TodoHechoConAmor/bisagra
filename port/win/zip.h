#pragma once
#include <functional>
#include <string>
// Saca un .zip entero (sin contraseñas ni archivos de más de 4 GB) en una carpeta. false: está dañado o no se puede escribir.
bool zip_saca(const std::string& zip, const std::string& carpeta, const std::function<void(double)>& va = {});
