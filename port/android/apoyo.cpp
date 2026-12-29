// Va dentro de la biblioteca de la traducción: el desenrollado de excepciones, por el del programa (sistema.cpp).
asm(".text\n.global _Unwind_Resume\n.hidden _Unwind_Resume\n.type _Unwind_Resume,%function\n_Unwind_Resume:\n    b bis_unwind_resume\n");
