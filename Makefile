# builds src/hobbit (console) and src/hobbit-sdl (SDL3 window)
all hobbit hobbit-sdl clean:
	$(MAKE) -C src $@
