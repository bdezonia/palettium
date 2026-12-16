# Convenient repository-root entry point; the existing recipes remain
# canonical and "make -f makefiles/Makefile ..." remains supported.
.DEFAULT_GOAL := all
include makefiles/Makefile
