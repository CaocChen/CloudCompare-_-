# qLineStats —— 直线统计插件
#
# 安装方式：把整个 qLineStats 目录复制到 CloudCompare 源码树的
#   plugins/core/Standard/qLineStats
# 然后在构建 CC 时打开选项： -DPLUGIN_STANDARD_QLINESTATS=ON
# （或 cmake-gui 中勾选 PLUGIN_STANDARD_QLINESTATS）

option( PLUGIN_STANDARD_QLINESTATS "Install qLineStats plugin" OFF )
if( PLUGIN_STANDARD_QLINESTATS )
	project( QLINESTATS_PLUGIN )
	AddPlugin( NAME ${PROJECT_NAME} )
	add_subdirectory( src )
endif()
