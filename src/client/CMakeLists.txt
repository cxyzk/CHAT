#指定可执行文件的源文件 当前目录下的所有源文件
aux_source_directory(. SRC_LIST)
#生成可执行文件
add_executable(ChatClient ${SRC_LIST})
#把可执行文件和库文件关联起来
target_link_libraries(ChatClient muduo_net muduo_base pthread)

