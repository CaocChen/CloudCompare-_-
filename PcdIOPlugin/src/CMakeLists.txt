# 插件实现源文件
target_sources( ${PROJECT_NAME}
	PRIVATE
		${CMAKE_CURRENT_LIST_DIR}/qPcdIO.cpp
)

# 类声明含 Q_OBJECT，需要 moc；qrc 资源需要 rcc
set_target_properties( ${PROJECT_NAME} PROPERTIES AUTOMOC ON AUTORCC ON )

# 源文件为 UTF-8 编码（含中文注释），MSVC 需显式指定
if( MSVC )
	target_compile_options( ${PROJECT_NAME} PRIVATE /utf-8 )
endif()
