# 対応表に載る Script と自動生成する接続入口を Build する
cue_add_game_scripts(CueGame_AfterglowVector)

# ローカル専用の機体は仮モデルとノズルの間隔が異なる
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../Content/Materials/LocalPlayer0.cuemat")
    foreach(module IN ITEMS CueGame_AfterglowVector CueGame_AfterglowVector.Static)
        if(TARGET ${module})
            target_compile_definitions(${module} PRIVATE AV_LOCAL_AIRCRAFT=1)
        endif()
    endforeach()
endif()
