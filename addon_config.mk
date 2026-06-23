meta:
	ADDON_NAME = ofxVectorEditor
	ADDON_DESCRIPTION = Generic ImGui vector path editor widget for openFrameworks
	ADDON_AUTHOR = @GitBruno
	ADDON_TAGS = "imgui" "vector" "bezier" "path" "editor"
	ADDON_URL = https://github.com/ofxyx/ofxVectorEditor

common:
	ADDON_DEPENDENCIES = ofxImGui

	# Declare explicitly — some setups (msys2 find / mixed path roots) omit this
	# file from PARSED_SOURCES and then link fails on ImVectorEditor::Editor::Draw.
	ADDON_SOURCES += src/ImGuiVectorEditor.cpp
	ADDON_SOURCES += src/ofxVectorEditor.cpp

	# Keep docs and metadata out of OF's source glob.
	ADDON_SOURCES_EXCLUDE = %.md
	ADDON_SOURCES_EXCLUDE += %.txt
