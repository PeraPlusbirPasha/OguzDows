idf_component_register(
    SRCS "bmi2.c" "bmi270.c"
    INCLUDE_DIRS "."
)

# Upstream Bosch Sensortec BSD-3-Clause sensor API; keep OğuzDows' stricter
# project warnings out of the vendored translation units.
target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wno-unused-parameter
    -Wno-sign-compare
    -Wno-maybe-uninitialized
)
