# **************************************************************************** #
#                           ft_traceroute Makefile                             #
# **************************************************************************** #

NAME		:= ft_traceroute

CC			:= cc
CFLAGS		:= -Wall -Wextra -Werror
INCLUDES	:= -Iinc

SRC_DIR		:= src
OBJ_DIR		:= obj

SRCS		:= main.c args.c resolve.c traceroute.c utils.c
OBJS		:= $(addprefix $(OBJ_DIR)/, $(SRCS:.c=.o))

all: $(NAME)

$(NAME): $(OBJS)
	$(CC) $(CFLAGS) $(OBJS) -o $(NAME)

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c inc/ft_traceroute.h | $(OBJ_DIR)
	$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)

clean:
	rm -rf $(OBJ_DIR)

fclean: clean
	rm -f $(NAME)

re: fclean all

COMPOSE	:= docker compose

docker-build:
	$(COMPOSE) build

up:
	$(COMPOSE) up -d

down:
	$(COMPOSE) down

docker-shell: docker-build
	$(COMPOSE) run --rm fttraceroute bash

.PHONY: all clean fclean re docker-build up down docker-shell
