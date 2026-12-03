CXX = c++
CXXFLAGS = -Wall -Wextra -Werror

NAME = webserv
SRCS = main.cpp server.cpp client.cpp request.cpp response.cpp timeout.cpp parser.cpp

all: $(NAME)

$(NAME):
	$(CXX) $(CXXFLAGS) $(SRCS) -o $(NAME)

clean:
	rm -f $(NAME)

re: clean all
