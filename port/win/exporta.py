# Lo que el programa ofrece a la DLL de la traducción: exporta.cpp (para enlazar bisagra.exe) y bisagra.def (para enlazar la DLL)
import sys
F='''__cxa_begin_catch __cxa_end_catch __cxa_rethrow __cxa_throw __gxx_personality_seh0 _Unwind_Resume _ZSt9terminatev
_Z11arm_resumedR10ArmContextjj _Z11nds_io_readiji _Z12arm_get_spsrRK10ArmContext _Z12arm_replacedR10ArmContextj _Z12arm_returnedR10ArmContextj
_Z12arm_set_modeR10ArmContextj _Z12arm_set_spsrR10ArmContextjj _Z12arm_user_regRK10ArmContexti _Z12nds_io_writeijji _Z12nds_stm_slowijPKjj
_Z13arm_cp15_readR10ArmContextiiii _Z13arm_interpretR10ArmContextj _Z13arm_undefinedR10ArmContextj _Z14arm_bad_returnR10ArmContextj
_Z14arm_cp15_writeR10ArmContextiiiij _Z16arm_set_user_regR10ArmContextij _Z16nds_code_writtenjj _Z17arm_context_savedR10ArmContext
_Z20arm_exception_returnR10ArmContextj _Z7arm_swiR10ArmContextjj _Z8arm_callR10ArmContextj _Z8arm_jumpR10ArmContextj _Z8arm_pollR10ArmContext
_Z16arm_restore_cpsrR10ArmContextj _Z16arm_interpret_toR10ArmContextjj _Z16arm_interpret_inR10ArmContextjjj
_ZN10ArmLandingC1ER10ArmContextPKjj _ZN10ArmLandingD1Ev memcpy memset memmove memcmp'''.split()
D='_ZTVN10__cxxabiv117__class_type_infoE g_arm_wait g_code_page g_dtcm_base g_dtcm_size g_mem'.split()
o=sys.argv[1]
open(o+'/exporta.cpp','w').write('asm(".section .drectve,\\"yn\\"\\n"\n'+''.join(f'    ".ascii \\" -export:{s}\\"\\n"\n' for s in F)+''.join(f'    ".ascii \\" -export:{s},data\\"\\n"\n' for s in D)+'    ".text\\n");\n')
open(o+'/bisagra.def','w').write('LIBRARY bisagra.exe\nEXPORTS\n'+''.join(f'{s}\n' for s in F)+''.join(f'{s} DATA\n' for s in D))
