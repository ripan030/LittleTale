cmake_minimum_required(VERSION 3.20)
project(anime_test CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(OpenCV REQUIRED COMPONENTS core dnn imgcodecs imgproc)

add_executable(anime_test anime_test.cpp)
target_compile_options(anime_test PRIVATE -Wall -Wextra)
target_link_libraries(anime_test PRIVATE ${OpenCV_LIBS})
