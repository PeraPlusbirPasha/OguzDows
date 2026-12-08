file(GLOB HELIX_SOURCES "src/*.c")
list(FILTER HELIX_SOURCES EXCLUDE REGEX "/sbr[^/]*\\.c$")
idf_component_register(SRCS ${HELIX_SOURCES} "allocator.c" INCLUDE_DIRS "src" "include")
target_compile_definitions(${COMPONENT_LIB} PRIVATE USE_DEFAULT_STDLIB)
# Upstream fixed-point code intentionally wraps signed arithmetic.
target_compile_options(${COMPONENT_LIB} PRIVATE -fwrapv -Wno-unused-variable -Wno-unused-but-set-variable)
