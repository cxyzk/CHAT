cmake_minimum_required(VERSION 3.5)
project(chat)
#编辑配置选项
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -g")
#导出编译数据库, 让 VSCode IntelliSense 按真实编译参数解析(含系统头路径), 重建 build 后自动生成
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# #全局指定可执行文件输出到 build/bin，避免子目录各自设置
# set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
#指定搜索的子目录
# add_subdirectory(testmuduo)
#配置最终的可执行文件的位置
set(EXECUTABLE_OUTPUT_PATH ${PROJECT_SOURCE_DIR}/bin)
#配置头文件的搜索路径
include_directories(${PROJECT_SOURCE_DIR}/include)
include_directories(${PROJECT_SOURCE_DIR}/include/server)
include_directories(${PROJECT_SOURCE_DIR}/include/server/db)
include_directories(${PROJECT_SOURCE_DIR}/include/client)

include_directories(${PROJECT_SOURCE_DIR}/include/server/model)
include_directories(${PROJECT_SOURCE_DIR}/include/server/dao)
include_directories(${PROJECT_SOURCE_DIR}/include/server/redis)
include_directories(${PROJECT_SOURCE_DIR}/thirdparty)
#加载子目录
add_subdirectory(src)

