# SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
# SPDX-License-Identifier: MIT

create_test(
  NAME CoreArgParserTests
  DEPENDS app
  LIBS arch base io
  SOURCE CoreArgParserTests.cpp
  WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/src/apps/deskflow-core"
)
target_sources(CoreArgParserTests PRIVATE ${CMAKE_SOURCE_DIR}/src/apps/deskflow-core/CoreArgParser.cpp)
target_include_directories(CoreArgParserTests PRIVATE ${CMAKE_SOURCE_DIR}/src/apps/deskflow-core)
