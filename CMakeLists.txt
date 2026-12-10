cmake_minimum_required(VERSION 4.2)
project(dylemat_wieznia)

set(CMAKE_CXX_STANDARD 20)

file(COPY ${CMAKE_SOURCE_DIR}/config
        DESTINATION ${CMAKE_BINARY_DIR})

add_executable(dylemat_wieznia GameMaster.cpp
        misc/Generators.h
        misc/NewDataTypes.cpp
        misc/NewDataTypes.h
        misc/Array2D.h
        misc/Intercoms.h
        misc/SignalHandlers.cpp
        misc/SignalHandlers.h

        opensource-lib/cpp-properties/Properties.h
        opensource-lib/cpp-properties/Properties.cpp
        opensource-lib/cpp-properties/PropertiesException.h
        opensource-lib/cpp-properties/PropertiesParser.h
        opensource-lib/cpp-properties/PropertiesParser.cpp
        opensource-lib/cpp-properties/PropertiesUtils.h
        opensource-lib/cpp-properties/PropertiesUtils.cpp
        opensource-lib/cpp-properties/PropertyNotFoundException.h
        subproc/Judge.cpp
        subproc/Prisoner.cpp

)
