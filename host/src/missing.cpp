// What the stand-ins of tools/gen_missing.py call: a system function that isn't written yet.
#include <stdio.h>
#include <stdlib.h>

extern "C" [[noreturn]] void pce_missing(const char* name) {
    fprintf(stderr, "Not written yet: %s\n", name);
    fflush(stderr);
    abort();
}

#if !defined(_WIN32)
// On Windows COFF, Clang emits linkonce typeinfo for polymorphic bases even when the key virtual method is undefined.
// On ELF (Linux/Android) and Mach-O (macOS/iOS), Itanium C++ ABI only emits typeinfo alongside the key function.
// Provide the three uninstantiated base classes' __si_class_type_info objects pointing to their real base typeinfo.
namespace {
struct SiClassTypeInfo {
    const void* vptr;
    const char* name;
    const void* base;
};
}  // namespace

extern "C" {
extern const void* _ZTVN10__cxxabiv120__si_class_type_infoE[];
extern const char _ZTIN2fs4FileE[];
extern const char _ZTIN4util9HandlePtrE[];
extern const char _ZTIN3gfx14ScreenSpaceObjE[];

extern const char _ZTSN4font8FontFileE[] = "N4font8FontFileE";
extern const char _ZTSN3wld3cam6TargetE[] = "N3wld3cam6TargetE";
extern const char _ZTSN3gfx9ShapedFogE[] = "N3gfx9ShapedFogE";

extern const SiClassTypeInfo _ZTIN4font8FontFileE = {
    &_ZTVN10__cxxabiv120__si_class_type_infoE[2], _ZTSN4font8FontFileE, _ZTIN2fs4FileE};
extern const SiClassTypeInfo _ZTIN3wld3cam6TargetE = {
    &_ZTVN10__cxxabiv120__si_class_type_infoE[2], _ZTSN3wld3cam6TargetE, _ZTIN4util9HandlePtrE};
extern const SiClassTypeInfo _ZTIN3gfx9ShapedFogE = {
    &_ZTVN10__cxxabiv120__si_class_type_infoE[2], _ZTSN3gfx9ShapedFogE, _ZTIN3gfx14ScreenSpaceObjE};
}
#endif
