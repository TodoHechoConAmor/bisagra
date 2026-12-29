// Va dentro de la DLL de la traducción (compilado de antemano): su entrada, lo que enseña y la lista de direcciones que
// el cargador de Windows no sabe corregir (datos del programa usados desde los datos de la DLL). Las corrige traduccion.cpp.
extern "C" {
extern char __RUNTIME_PSEUDO_RELOC_LIST__, __RUNTIME_PSEUDO_RELOC_LIST_END__;
__declspec(dllexport) int bis_apoyo = 1;
__declspec(dllexport) const void* bis_corrige(int fin) { return fin ? &__RUNTIME_PSEUDO_RELOC_LIST_END__ : &__RUNTIME_PSEUDO_RELOC_LIST__; }
void _pei386_runtime_relocator() {}                         // (el enlazador la exige; aquí la corrección la hace el programa)
int DllMainCRTStartup(void*, unsigned, void*) { return 1; }
}
asm(".section .drectve,\"yn\"\n.ascii \" -export:bis_modules,data -export:bis_nmodules,data -export:bis_abi,data\"\n.text\n");
