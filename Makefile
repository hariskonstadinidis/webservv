CXX = c++
CXXFLAGS = -Wall -Wextra -Werror -std=c++17 -MMD -MP

NAME = webserv
BUILD_DIR = build
# ---- CGI (added): cgi.cpp in the SRCS list below ----
SRCS = main.cpp server.cpp client.cpp request.cpp response.cpp timeout.cpp routing.cpp \
	request_parser.cpp cgi.cpp config_utils.cpp config_directives.cpp config_parser.cpp listeners.cpp \
	post_checks.cpp multipart_parser.cpp upload_storage.cpp upload_handler.cpp \
	file_utils.cpp mime_types.cpp url_encoding.cpp directory_listing.cpp get_handler.cpp \
	delete_handler.cpp
OBJS = $(addprefix $(BUILD_DIR)/, $(SRCS:.cpp=.o))
DEPS = $(OBJS:.o=.d)

all: $(NAME)

$(NAME): $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $(NAME)

$(BUILD_DIR)/%.o: %.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

test: $(NAME)
	$(MAKE) -C tests test

clean:
	rm -rf $(BUILD_DIR)

fclean: clean
	rm -f $(NAME)

re: fclean all

-include $(DEPS)

.PHONY: all test clean fclean re
