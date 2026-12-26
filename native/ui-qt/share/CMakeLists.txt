add_executable(FreeSCPShare MACOSX_BUNDLE Share.mm)
set_target_properties(FreeSCPShare PROPERTIES
  MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist"
  BUNDLE_EXTENSION appex OBJCXX_STANDARD 17)
target_compile_options(FreeSCPShare PRIVATE -fobjc-arc -fapplication-extension)
target_link_options(FreeSCPShare PRIVATE -Wl,-e,_NSExtensionMain -fapplication-extension)
target_link_libraries(FreeSCPShare PRIVATE "-framework AppKit" "-framework UniformTypeIdentifiers")
add_custom_command(TARGET FreeSCPShare POST_BUILD
  COMMAND /usr/bin/codesign --force --sign - --entitlements
  "${CMAKE_CURRENT_SOURCE_DIR}/share.entitlements" "$<TARGET_BUNDLE_DIR:FreeSCPShare>" VERBATIM)
