CXX = g++
CXXFLAGS = -Wall -g
OBJS = command.o tokenizer.o
TARGET = myshell

all: $(TARGET)

# Link the object files into the final executable
$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $(TARGET) $(OBJS)

# Compile command.cc into command.o
command.o: command.cc command.h tokenizer.h
	$(CXX) $(CXXFLAGS) -c command.cc

# Compile tokenizer.cc into tokenizer.o
tokenizer.o: tokenizer.cc tokenizer.h
	$(CXX) $(CXXFLAGS) -c tokenizer.cc

# Clean up build files
clean:
	rm -f $(OBJS) $(TARGET)

# Run the shell
run: $(TARGET)
	./$(TARGET)
