/* Stub replacement for LMGR326B.DLL -- the FLEXlm licence manager shipped with
 * CodeWarrior for PS2 2.4.
 *
 * mwccps2.exe imports exactly three symbols from it, all by ordinal, and all
 * __cdecl.  The signatures below are not guessed: they were read off the call
 * sites in mwccps2.exe (see tools/lmstub/README.md).
 *
 *   0041878F..004187BC   7 pushes, `add esp, 0x1c`   -> lp_checkout, 7 args
 *   004187B7 `test eax, eax` / `jne` error path      -> 0 means success
 *   00418808 / 0041881F  1 push, `pop ecx`           -> lp_errstring/lp_checkin
 *
 * The caller passes arg7 as `LP_HANDLE **`, then later hands *job back to
 * lp_checkin and lp_errstring, so we must leave that slot in a state those
 * two accept.  NULL is fine because both of ours ignore it.
 */

#include <windows.h>

/* FLEXlm's LP_HANDLE is opaque to the caller; it only ever stores and forwards
 * the pointer, so nothing here needs a real object behind it. */

__declspec(dllexport) int __cdecl
lp_checkout(void *lc_key, int policy, const char *feature, const char *version,
            int nlic, const char *license_file_list, void **job)
{
    (void)lc_key; (void)policy; (void)feature;
    (void)version; (void)nlic; (void)license_file_list;

    if (job)
        *job = NULL;
    return 0;                   /* 0 == licence granted */
}

__declspec(dllexport) void __cdecl
lp_checkin(void *job)
{
    (void)job;
}

__declspec(dllexport) const char * __cdecl
lp_errstring(void *job)
{
    (void)job;
    return "no error";
}

BOOL WINAPI
DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)inst; (void)reason; (void)reserved;
    return TRUE;
}
