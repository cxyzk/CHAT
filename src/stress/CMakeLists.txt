aux_source_directory(. STRESS_SRC)
add_executable(ChatStress ${STRESS_SRC})
target_link_libraries(ChatStress pthread)
