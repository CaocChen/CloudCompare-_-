# qPcdIO —— PCD 点云读取插件
#
# 安装方式：把整个 qPcdIO 目录复制到 CloudCompare 源码树的
#   plugins/core/IO/qPcdIO
# 构建 CC 时打开选项： -DPLUGIN_IO_QPCDIO=ON

cmake_minimum_required( VERSION 3.5 )

option( PLUGIN_IO_QPCDIO "Install qPcdIO plugin (PCD point cloud reader)" OFF )

if( PLUGIN_IO_QPCDIO )
	project( QPCDIO_PLUGIN )
	AddPlugin( NAME ${PROJECT_NAME} TYPE io )
	add_subdirectory( src )
endif()
