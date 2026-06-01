#指定可执行文件的源文件 当前目录下的所有源文件
aux_source_directory(. SOURCE_DIR)
aux_source_directory(./db DB_DIR)
aux_source_directory(./dao DAO_DIR)
aux_source_directory(./redis REDIS_DIR)
#生成可执行文件
add_executable(ChatServer ${SOURCE_DIR} ${DB_DIR} ${DAO_DIR} ${REDIS_DIR})
#把可执行文件和库文件关联起来
target_link_libraries(ChatServer muduo_net muduo_base mysqlclient crypto pthread hiredis)
