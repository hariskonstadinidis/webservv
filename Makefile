CXX = c++
CXXFLAGS = -Wall -Wextra -Werror -std=c++17

NAME = webserv
SRCS = main.cpp server.cpp client.cpp request.cpp response.cpp timeout.cpp \
config_utils.cpp config_directives.cpp config_parser.cpp listeners.cpp

all: $(NAME)

$(NAME):
	$(CXX) $(CXXFLAGS) $(SRCS) -o $(NAME)

clean:
	rm -f $(NAME)

re: clean all
