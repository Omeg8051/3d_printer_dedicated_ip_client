CC = gcc
APP_NAME = printer_face

FLAGS = -g

SRC_DIR = ./src

SRCS =$(wildcard $(SRC_DIR)/*.c) $(wildcard $(SRC_DIR)/*.cpp)
#default: compile link

link: $(SRCS)
	@$(CC) $(FLAGS) -o $(APP_NAME) $^
