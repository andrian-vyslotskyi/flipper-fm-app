.PHONY: test

test:
	@build_dir=$$(mktemp -d) || exit 1; \
	trap 'rm -rf "$$build_dir"' EXIT; \
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -Werror -pedantic \
		-I. src/scan/fm_map.c tests/test_fm_map.c $(LDFLAGS) -o "$$build_dir/test_fm_map" && \
		"$$build_dir/test_fm_map"
