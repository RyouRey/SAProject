# Membuat CMakeLists.txt libGTASA (arm64) dari daftar unit Almamu (tools/configure.py --arch arm64).
# Pakai: python3 gencmake.py units64.json > CMakeLists.txt   (path source relatif ke folder gtasa/)
import json,sys
units=json.load(open(sys.argv[1]))
groups={}
for src,opts,extra in units:
    lib='--lib' in opts
    lang='c' if '--c' in opts else 'c++'
    ex=[x for x in extra.split() if x!='-w']
    key=(lib,lang,' '.join(ex))
    groups.setdefault(key,[]).append(src)
o=[]
o.append('''# libGTASA.so dari source decompile github.com/Almamu/gtasa-android-matching (arm64, bukan build identik byte)
# Dibuat oleh gencmake.py dari config/units-arm64.csv: 711 unit, urutan sesuai aslinya.
cmake_minimum_required(VERSION 3.18)
project(GTASA C CXX)

set(G ${CMAKE_CURRENT_SOURCE_DIR}/gtasa)
set(JNILIBS ${CMAKE_CURRENT_SOURCE_DIR}/../jniLibs/${ANDROID_ABI})

# flag dari tools/cc.sh --arch arm64 (docs/toolchain.md#arm64-flags), disesuaikan untuk clang NDK baru
set(COMMON -O2 -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -fno-strict-aliasing -fstack-protector -funwind-tables -fno-math-errno -ffp-contract=fast
    -Wno-everything)
set(CXXONLY -std=gnu++14 -fno-exceptions -fno-rtti)
''')
names=[]
for i,((lib,lang,ex),srcs) in enumerate(groups.items()):
    n='G%d'%i; names.append((n,lib,lang,ex))
    o.append('set(%s\n    %s)'%(n,'\n    '.join('"${G}/'+s+'"' for s in srcs)))
    fl=['${COMMON}']+(['${CXXONLY}'] if lang=='c++' else [])+([] if lib else ['-ffinite-math-only'])
    fl+=[x.replace('-Isrc','-I${G}/src').replace('-Ithirdparty','-I${G}/thirdparty') for x in ex.split()]
    o.append('set_source_files_properties(${%s} PROPERTIES LANGUAGE %s COMPILE_OPTIONS "%s")\n'%(
        n,'CXX' if lang=='c++' else 'C',';'.join(fl)))
o.append('add_library(GTASA SHARED %s)'%' '.join('${%s}'%n for n,*_ in names))
o.append('''
# lib asli dari APK (tidak ada source-nya / dipakai apa adanya)
add_library(SCAnd SHARED IMPORTED)
set_target_properties(SCAnd PROPERTIES IMPORTED_LOCATION ${JNILIBS}/libSCAnd.so)
add_library(OpenAL64 SHARED IMPORTED)
set_target_properties(OpenAL64 PROPERTIES IMPORTED_LOCATION ${JNILIBS}/libOpenAL64.so)

target_link_libraries(GTASA SCAnd OpenAL64 android log EGL GLESv2 OpenSLES dl m)
target_link_options(GTASA PRIVATE -Wl,--build-id=sha1 -Wl,-z,max-page-size=16384)
''')
print('\n'.join(o))
