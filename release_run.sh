#!/bin/bash

../../.local/share/JetBrains/Toolbox/apps/clion/plugins/cmake/bin/cmake/linux/x64/bin/cmake \
	-DCMAKE_BUILD_TYPE=Release \
	-G "Unix Makefiles" \
	-S . \
	-B ./cmake-build-release

../../.local/share/JetBrains/Toolbox/apps/clion/plugins/cmake/bin/cmake/linux/x64/bin/cmake \
	--build ./cmake-build-release \
	--target dylemat_wieznia \
	-- -j 4

shift

echo "Run arguments $@"
./cmake-build-release/dylemat_wieznia $@
