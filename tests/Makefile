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
DEPS = $(OBJS:.o=.d)

all: $(NAME)

test: $(NAME)
	./$(NAME)

$(NAME): $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $(NAME)

$(BUILD_DIR)/%.o: %.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

# the code under test, compiled from the project root
$(BUILD_DIR)/request_parser.o: ../request_parser.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

clean:
	rm -rf $(BUILD_DIR)

fclean: clean
	rm -f $(NAME)

re: fclean all

-include $(DEPS)

.PHONY: all test clean fclean re
