// Windows GLUT shim for course glut32.lib.
// The bundled third_party/glut/LIB/glut32.lib lacks 4 symbols that GLUT32.DLL
// actually exports (__glutInitWithExit, __glutCreateWindowWithExit,
// glutKeyboardUpFunc, glutSpecialUpFunc). Building with /DGLUT_DISABLE_ATEXIT_HACK
// removes the first two; this file forwards the two UpFunc calls at runtime.
typedef void* HMOD;
extern "C" __declspec(dllimport) HMOD __stdcall GetModuleHandleA(const char* name);
extern "C" __declspec(dllimport) void* __stdcall GetProcAddress(HMOD mod, const char* name);

extern "C" void __stdcall glutKeyboardUpFunc(void (__cdecl *func)(unsigned char, int, int)) {
    typedef void (__stdcall *PFN)(void (__cdecl *)(unsigned char, int, int));
    static PFN pfn = 0;
    if (!pfn) pfn = (PFN)GetProcAddress(GetModuleHandleA("GLUT32.DLL"), "glutKeyboardUpFunc");
    if (pfn) pfn(func);
}

extern "C" void __stdcall glutSpecialUpFunc(void (__cdecl *func)(int, int, int)) {
    typedef void (__stdcall *PFN)(void (__cdecl *)(int, int, int));
    static PFN pfn = 0;
    if (!pfn) pfn = (PFN)GetProcAddress(GetModuleHandleA("GLUT32.DLL"), "glutSpecialUpFunc");
    if (pfn) pfn(func);
}
