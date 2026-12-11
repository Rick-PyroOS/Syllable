# libos's headers go in headers/os; libsyllable's (../syllable) stay in headers
DIST_TARGET_PATH := $(IMAGE)/system/development/headers/os

all:

deps:
	ln -sf atheos syllable

install:
	@mkdir -p $(DIST_TARGET_PATH)
	@cp -rp * $(DIST_TARGET_PATH)/
	@ln -sf atheos $(DIST_TARGET_PATH)/syllable
	rm -rf $(DIST_TARGET_PATH)/CVS
	rm -f $(DIST_TARGET_PATH)/Makefile $(DIST_TARGET_PATH)/CMakeLists.txt

doc:

install-doc:

dist: install

clean:
