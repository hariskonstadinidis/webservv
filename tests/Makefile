# Parser tests (doctest). From the project root:  make -C tests
#   make          build the tests only
#   make test     build and run all tests
#   ./parser_tests -tc="*chunked*"     run only matching test cases
#   ./parser_tests -s                  also show passing checks
#   ./parser_tests --no-skip           include skipped (not yet implemented) tests

CXX = c++
CXXFLAGS = -Wall -Wextra -Werror -std=c++17 -I.. -MMD -MP

NAME = parser_tests
BUILD_DIR = build
OBJS = $(BUILD_DIR)/test_main.o $(BUILD_DIR)/test_request_parser.o $(BUILD_DIR)/request_parser.o
# ---- CGI (added) ----
# CGI tests: test_cgi.cpp + the server code the CGI module uses (everything but main.cpp's main)
CGI_NAME = cgi_tests
CGI_OBJS = $(BUILD_DIR)/test_main.o $(BUILD_DIR)/test_cgi.o \
	$(addprefix $(BUILD_DIR)/, cgi.o client.o request.o response.o timeout.o listeners.o request_parser.o \
	routing.o post_checks.o multipart_parser.o upload_storage.o upload_handler.o \
	file_utils.o mime_types.o url_encoding.o directory_listing.o get_handler.o delete_handler.o)
# ---- end CGI ----
DEPS = $(OBJS:.o=.d)
# ---- CGI (added) ----
DEPS += $(CGI_OBJS:.o=.d)
# ---- end CGI ----

all: $(NAME) $(CGI_NAME)    # CGI (added): $(CGI_NAME)

test: $(NAME) $(CGI_NAME)   # CGI (added): $(CGI_NAME)
	./$(NAME)
# ---- CGI (added) ----
	./$(CGI_NAME)
# ---- end CGI ----

$(NAME): $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $(NAME)

$(BUILD_DIR)/%.o: %.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

# ---- CGI (added) ----
$(CGI_NAME): $(CGI_OBJS)
	$(CXX) $(CXXFLAGS) $(CGI_OBJS) -o $(CGI_NAME)

# other project files the CGI tests need, compiled from the project root
$(BUILD_DIR)/%.o: ../%.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@
# ---- end CGI ----

# the code under test, compiled from the project root
$(BUILD_DIR)/request_parser.o: ../request_parser.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

clean:
	rm -rf $(BUILD_DIR)

fclean: clean
	rm -f $(NAME)
# ---- CGI (added) ----
	rm -f $(CGI_NAME)
# ---- end CGI ----

re: fclean all

-include $(DEPS)

.PHONY: all test clean fclean re
