CC ?= cc
CFLAGS_CONTRACTS := -std=c11 -Wall -Wextra -Werror -fsyntax-only

.PHONY: check-contracts
check-contracts:
	$(CC) $(CFLAGS_CONTRACTS) tests/contracts/header_compile_test.c

