cmake_minimum_required(VERSION 3.16)
project(script_check CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(libDir "${CMAKE_CURRENT_SOURCE_DIR}/../../src/lib")
file(GLOB angelscriptSources
	"${libDir}/angelscript/source/*.cpp"
	"${libDir}/angelscript/add_on/aatc/*.cpp"
	"${libDir}/angelscript/add_on/scriptarray/*.cpp"
	"${libDir}/angelscript/add_on/scriptbuilder/*.cpp"
	"${libDir}/angelscript/add_on/scriptdictionary/*.cpp"
	"${libDir}/angelscript/add_on/scriptmath/*.cpp"
	"${libDir}/angelscript/add_on/scriptstdstring/*.cpp"
	"${libDir}/angelscript/add_on/weakref/*.cpp"
)
if (MSVC)
	enable_language(ASM_MASM)
	list(APPEND angelscriptSources "${libDir}/angelscript/source/as_callfunc_x64_msvc_asm.asm")
endif ()

find_package(Threads REQUIRED)

add_executable(script_check script_check.cpp ${angelscriptSources})
target_include_directories(script_check PRIVATE "${libDir}" "${libDir}/angelscript/include")
target_link_libraries(script_check PRIVATE Threads::Threads)
