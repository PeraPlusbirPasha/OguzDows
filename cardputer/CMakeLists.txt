# This project intentionally stays separate from the desktop/Pi image build.
cmake_minimum_required(VERSION 3.16)
set(PROJECT_VER "0.2.0-rc27-lowram-modalfix")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(oguzdows_cep)
