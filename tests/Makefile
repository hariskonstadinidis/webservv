# Parser tests (doctest). From the project root:  make -C tests
#   make          build the tests only
#   make test     build and run all tests
#   ./parser_tests -tc="*chunked*"     run only matching test cases
#   ./parser_tests -s                  also show passing checks
#   ./parser_tests --no-skip           include skipped (not yet implemented) tests

CXX = c++
CXXFLAGS = -Wall -Wextra -Werror -std=c++17 -I../include -MMD -MP

NAME = parser_tests
BUILD_DIR = build
OBJS = $(BUILD_DIR)/test_main.o $(BUILD_DIR)/test_request_parser.o $(BUILD_DIR)/request_parser.o
# CGI tests: test_cgi.cpp plus the server code the CGI module uses (everything but main.cpp)
CGI_NAME = cgi_tests
CGI_OBJS = $(BUILD_DIR)/test_main.o $(BUILD_DIR)/test_cgi.o \
	$(addprefix $(BUILD_DIR)/, cgi.o client.o request.o response.o timeout.o listeners.o request_parser.o \
	routing.o post_checks.o multipart_parser.o upload_storage.o upload_handler.o \
	file_utils.o mime_types.o url_encoding.o directory_listing.o get_handler.o delete_handler.o)
DEPS = $(OBJS:.o=.d)
DEPS += $(CGI_OBJS:.o=.d)

all: $(NAME) $(CGI_NAME)

test: $(NAME) $(CGI_NAME)
	./$(NAME)
	./$(CGI_NAME)

$(NAME): $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $(NAME)

$(BUILD_DIR)/%.o: %.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(CGI_NAME): $(CGI_OBJS)
	$(CXX) $(CXXFLAGS) $(CGI_OBJS) -o $(CGI_NAME)

# other project files the CGI tests need, compiled from the project root
$(BUILD_DIR)/%.o: ../src/%.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

# the code under test, compiled from the project root
$(BUILD_DIR)/request_parser.o: ../src/request_parser.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

clean:
	rm -rf $(BUILD_DIR)

fclean: clean
	rm -f $(NAME)
	rm -f $(CGI_NAME)

re: fclean all

-include $(DEPS)

.PHONY: all test clean fclean re
