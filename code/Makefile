# Lesson11 自包含构建（自建蓝球+橙三角、三种着色、纹理、shadow map）
CXX      := clang++
CXXFLAGS := -O2 -std=c++11 -Wall -Wextra -Wno-invalid-utf8 -g -DGL_SILENCE_DEPRECATION
LDFLAGS  := -framework OpenGL -framework GLUT

all: main

main: main.cpp $(wildcard *.h)
	$(CXX) $(CXXFLAGS) main.cpp $(LDFLAGS) -o main

run: main
	./main

objshot: main
	./main --headless --out scene.ppm

shadow: main
	./main --headless --shading phong --tx 0 --out shadow_on.ppm
	./main --headless --shading phong --noshadow --tx 0 --out shadow_off.ppm
	./main --headless --shading phong --tx 1.0 --out shadow_move.ppm

clean:
	rm -f main

.PHONY: all run objshot shadow clean
