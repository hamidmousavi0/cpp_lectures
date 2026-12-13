/*
=====================================================================================
Lecture 11: RAII, Smart Pointers and Building C++ Projects
=====================================================================================

0) Recap: what is the problem with this?
         void adjustToCorrectSpeed() {
             int distanceToMars = getDistanceToMars();
             int speed = getSpeed(distanceToMars);
             if (speed < targetSpeed()) {
                 speedUp();
             } else {
                 shutDown();
             }
         }
   - Every function call can throw an exception, so there are many hidden ways out of this
     function. Code with many paths is hard to check.
   - Plan for today:
         1. RAII:           how do we make sure resources are always released?
         2. Smart pointers: RAII for heap memory (unique_ptr, shared_ptr, weak_ptr).
         3. Building:       how does g++ turn .cpp files into a program? Make and CMake.

1) The problem: resources have a lifetime
   - Every Fruit has a lifetime:
         buy it      Fruit* banana = new Fruit("banana");
         use it      banana->getName();
         dispose it  delete banana;
     Forget the last step ---> a MEMORY LEAK.
   - An early return skips the delete, and so does every exception:
         void lunch(bool hungry) {
             Fruit* banana = new Fruit("banana");
             if (hungry) {
                 return;                   // leak: delete is never reached
             }
             banana->getName();
             delete banana;
         }
   - Another example: if an exception is thrown before delete, we leak p.
         std::string returnNameCheckPawsome(int petId) {
             Pet* p = new Pet(petId);
             if (p->type() == "Dog") {
                 std::cout << p->firstName() << std::endl;
             }
             std::string returnStr = p->firstName();
             delete p;
             return returnStr;
         }
   - More ways out == more places to forget clean up.
   - Example: see section 1 of the code below.

2) It is not just about pointers
   - All resources must be released after they are acquired:
         Heap memory      new         ---> delete
         Files            open()      ---> close()
         Locks            lock()      ---> unlock()      (or try_lock())
         Network sockets  connect()   ---> close()
   - Q: How can we ensure that we release resources, even when an exception is thrown?

3) RAII: Resource Acquisition Is Initialization
   - Rule 1: all resources used by a class are ACQUIRED in the CONSTRUCTOR.
   - Rule 2: all resources used by a class are RELEASED in the DESTRUCTOR.
   - Q: Why does it work? A: the destructor runs on EVERY way out of a scope
        (normal end, early return, exception).
   - RAII in action:
         class LunchBox {
         public:
             LunchBox(std::string name) : fruit(new Fruit(name)) {}
             ~LunchBox() { delete fruit; }
         private:
             Fruit* fruit;
         };
   - Is this RAII compliant?
         void printFile() {
             std::ifstream input;
             input.open("hamlet.txt");
             std::string line;
             while (std::getline(input, line)) {
                 std::cout << line << std::endl;
             }
             input.close();
         }
     No: the file is opened and closed in our code, not in the constructor and destructor.
     Fix: std::ifstream input("hamlet.txt"); the destructor closes the file for us.
   - RAII in the standard library:
         Files:  std::ifstream / std::ofstream   open in the constructor, close in the destructor.
         Locks:  std::lock_guard                 locks in the constructor, unlocks in the
                                                 destructor.
         Memory: smart pointers                  see sections 4 to 7.
   - Example: see section 3 of the code below.

4) Smart pointers: std::unique_ptr
   - Avoid calling new and delete explicitly. new returns a raw pointer, and if that raw
     pointer is the only thing remembering the memory ---> leak.
   - A SMART POINTER is a class that wraps a pointer: it acquires the memory in the
     constructor and frees it in the destructor (#include <memory>).
   - Three types:
         std::unique_ptr   uniquely owns its resource, cannot be copied.
         std::shared_ptr   can be copied; the memory is freed when the LAST shared_ptr
                           goes out of scope.
         std::weak_ptr     looks at a shared_ptr's object without owning it; designed to
                           break circular dependencies.
   - BAD:
         void rawPtrFn() {
             Node* n = new Node;
             // do something with n
             delete n;
         }
   - GOOD:
         void rawPtrFn() {
             std::unique_ptr<Node> n{new Node};
             // do something with n
         }   // freed automatically here
   - Why can't we copy a unique_ptr?
         std::unique_ptr<Node> copy = n;   // ERROR: if n's destructor runs, the copy points
                                           // to deallocated memory (double delete!)
     But we can MOVE it, which transfers ownership:
         std::unique_ptr<Node> owner = std::move(n);   // n is now nullptr
   - Example: see section 4 of the code below.

5) std::shared_ptr
   - shared_ptr solves the copy problem: copies share ownership, and the memory is freed
     when ALL the shared pointers go out of scope.
   - Under the hood, a shared_ptr holds two pointers:
         shared_ptr ---> pointer to the T object (the data)
                    ---> pointer to a CONTROL BLOCK (reference count, weak count, ...)
   - .use_count() returns how many shared_ptrs currently own the object.
   - Example: see section 5 of the code below.

6) Initializing smart pointers: make_unique and make_shared
   - We could write:
         std::unique_ptr<T> uniquePtr{new T};
         std::shared_ptr<T> sharedPtr{new T};
     Q: but we are still calling new?! A: we should not.
   - Instead write:
         std::unique_ptr<T> uniquePtr = std::make_unique<T>();
         std::shared_ptr<T> sharedPtr = std::make_shared<T>();
         std::weak_ptr<T>   wp        = sharedPtr;
     (make_shared also allocates the object and the control block in one allocation.)
   - Example: see section 6 of the code below.

7) std::weak_ptr and circular dependencies
   - A weak_ptr can look at an object owned by a shared_ptr WITHOUT claiming ownership.
     Q: Does it affect the reference count? A: No.
   - To use the object, call .lock(): it returns a shared_ptr (empty if the object is gone).
   - Circular dependency: if A owns B and B owns A with shared_ptrs, the reference counts
     never reach zero and NEITHER destructor runs ---> leak.
   - Fix: make one direction a weak_ptr:
         class B;
         class A {
         public:
             std::shared_ptr<B> ptr_to_b;
             ~A() { std::cout << "All A resources deallocated"; }
         };
         class B {
         public:
             std::weak_ptr<A> ptr_to_a;
             ~B() { std::cout << "All B resources deallocated"; }
         };
         int main() {
             std::shared_ptr<A> a = std::make_shared<A>();
             std::shared_ptr<B> b = std::make_shared<B>();
             a->ptr_to_b = b;
             b->ptr_to_a = a;
         }   // both destructors run
   - Example: see section 7 of the code below.

8) Building C++: what does g++ actually do?
   - g++ main.cpp -o main   ---> the output is a binary; run it with ./main
   - Four steps:
         1. Preprocessing  expand #include, #define and macros ---> expanded source (.i)
         2. Compilation    translate C++ into assembly (.s)
         3. Assembly       convert assembly into machine code ---> OBJECT FILE (.o):
                           compiled machine code for one TRANSLATION UNIT (one .cpp file).
         4. Linking        combine object files (+ libraries) into the final executable.
   - You can stop after each step:
         g++ -E main.cpp -o main.i   // preprocess only
         g++ -S main.cpp -o main.s   // compile to assembly
         g++ -c main.cpp -o main.o   // compile and assemble to an object file
         g++ main.o -o main          // link

9) Libraries
   - A bunch of .o files that other people and projects might want to use can be bundled
     into a LIBRARY.
   - Static library (.a on Linux, .lib on Windows): an archive of .o files. The linker copies
     the needed machine code directly into your executable: no external dependency at run
     time.
         ar rcs libfoo.a foo.o bar.o
   - Shared library (.so on Linux, .dll on Windows): the library must be present at run time.
         g++ -fPIC -shared foo.cpp bar.cpp -o libfoo.so   // build a shared library
         g++ main.cpp -L. -lfoo -o main                   // link your program against it
         // -L.    = "look in the current directory for libraries"
         // -lfoo  = "link against libfoo.so" (the lib prefix and extension are implied)

10) Makefiles and make
   - make is a BUILD SYSTEM: a program that helps us compile.
         - We do not need to recompile every single file in the project: make tracks which
           files have changed since the last compile.
         - We can specify which compiler and flags we want to use.
   - To use make, we need a file called Makefile:
         # Compiler
         CXX = g++

         # Compiler flags
         CXXFLAGS = -std=c++20

         # Source files and target
         SRCS = $(wildcard *.cpp)
         TARGET = main

         # Default target
         all:
             $(CXX) $(CXXFLAGS) $(SRCS) -o $(TARGET)

         # Clean up
         clean:
             rm -rf $(TARGET)
     (The command lines under a target must start with a TAB, not spaces.)
   - Run:  make         builds the default target (all)
           make clean   removes the executable

11) CMake
   - CMake is a BUILD SYSTEM GENERATOR: it generates a Makefile for us.
     A higher-level abstraction over Makefiles (and works across platforms).
   - CMakeLists.txt:
         cmake_minimum_required(VERSION 3.10)
         project(cs106l_classes)
         set(CMAKE_CXX_STANDARD 20)
         file(GLOB SRC_FILES "*.cpp")          # wildcard search for all .cpp files
         add_executable(main ${SRC_FILES})
         find_package(OpenSSL REQUIRED)        # search standard system paths for an
                                               # already-built library + its headers
         target_link_libraries(main PRIVATE OpenSSL::SSL)   # link the library into main
   - How to use:
         1. Write CMakeLists.txt.
         2. Make a build folder within the project:   mkdir build
         3. Go into the build folder:                 cd build
         4. cmake ..     runs cmake on CMakeLists.txt and generates a Makefile
         5. make         builds the project
         6. ./main       executes your program

12) Summary
   - Every resource (memory, files, locks, sockets) must be released, on EVERY way out of a
     function, including early returns and exceptions.
   - RAII: acquire in the constructor, release in the destructor. Destructors always run.
   - Avoid raw new and delete: use std::make_unique and std::make_shared.
   - unique_ptr: one owner, cannot be copied, can be moved.
   - shared_ptr: shared ownership with a reference count in a control block.
   - weak_ptr: observes without owning, breaks circular dependencies.
   - g++ pipeline: preprocess ---> compile ---> assemble (.o) ---> link.
   - Static libraries are copied into the executable, shared libraries are loaded at run time.
   - make rebuilds what changed using a Makefile; CMake generates the Makefile for us.
*/
#include <cstdio>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>

// A small class that prints when it is created and destroyed, so we can see lifetimes.
class Fruit {
public:
    Fruit(std::string name) : name(std::move(name)) {
        std::cout << "  [buy " << this->name << "]\n";
    }
    ~Fruit() { std::cout << "  [dispose " << name << "]\n"; }
    std::string getName() const { return name; }

private:
    std::string name;
};

// =====================================================================================
// 1) The problem: resources have a lifetime
// =====================================================================================
void lunchLeaky(bool hungry) {
    Fruit* banana = new Fruit("banana");
    if (hungry) {
        return;  // leak: delete is never reached, no "[dispose banana]" is printed
    }
    std::cout << "  eating " << banana->getName() << '\n';
    delete banana;
}

int main1() {
    std::cout << " not hungry:\n";
    lunchLeaky(false);
    std::cout << " hungry (early return):\n";
    lunchLeaky(true);
    return 0;
}

// =====================================================================================
// 3) RAII
// =====================================================================================
class LunchBox {
public:
    LunchBox(const std::string& name) : fruit(new Fruit(name)) {}  // acquire
    ~LunchBox() { delete fruit; }                                   // release
    LunchBox(const LunchBox&) = delete;  // copying would delete the fruit twice
    LunchBox& operator=(const LunchBox&) = delete;
    std::string getName() const { return fruit->getName(); }

private:
    Fruit* fruit;
};

void lunchRAII(bool hungry) {
    LunchBox box("apple");
    if (hungry) {
        return;  // the destructor of box still runs
    }
    std::cout << "  eating " << box.getName() << '\n';
}

void lunchThrows() {
    LunchBox box("orange");
    throw std::runtime_error("dropped the lunch box");  // the destructor still runs
}

// RAII for files: the constructor opens the file, the destructor closes it.
void printFile(const std::string& filename) {
    std::ifstream input(filename);
    std::string line;
    while (std::getline(input, line)) {
        std::cout << "  " << line << '\n';
    }
}  // input is closed here, no input.close() needed

// RAII for locks: lock_guard locks in the constructor, unlocks in the destructor.
std::mutex counterMutex;
int counter = 0;
void increment() {
    std::lock_guard<std::mutex> lock(counterMutex);
    ++counter;
}  // unlocked here, even if an exception is thrown

int main3() {
    std::cout << " hungry (early return):\n";
    lunchRAII(true);
    std::cout << " exception:\n";
    try {
        lunchThrows();
    } catch (const std::runtime_error& e) {
        std::cout << "  caught: " << e.what() << '\n';
    }

    const std::string filename = "lec11_hamlet.txt";
    {
        std::ofstream out(filename);  // opened here
        out << "To be, or not to be,\nthat is the question.\n";
    }  // closed here
    printFile(filename);
    std::remove(filename.c_str());

    increment();
    increment();
    std::cout << "  counter: " << counter << '\n';
    return 0;
}

// =====================================================================================
// 4) std::unique_ptr
// =====================================================================================
int main4() {
    {
        std::unique_ptr<Fruit> kiwi{new Fruit("kiwi")};  // works, but prefer make_unique
        std::cout << "  using " << kiwi->getName() << '\n';
        // std::unique_ptr<Fruit> copy = kiwi;   // ERROR: unique_ptr cannot be copied

        std::unique_ptr<Fruit> owner = std::move(kiwi);  // moving transfers ownership
        std::cout << "  kiwi is " << (kiwi ? "not null" : "null") << " after the move\n";
        std::cout << "  owner holds " << owner->getName() << '\n';
    }  // owner goes out of scope: the kiwi is disposed
    std::cout << "  end of main4\n";
    return 0;
}

// =====================================================================================
// 5) std::shared_ptr
// =====================================================================================
int main5() {
    std::shared_ptr<Fruit> p1 = std::make_shared<Fruit>("mango");
    std::cout << "  use_count: " << p1.use_count() << '\n';  // 1
    {
        std::shared_ptr<Fruit> p2 = p1;  // copying is allowed: shared ownership
        std::cout << "  use_count: " << p1.use_count() << '\n';  // 2
    }  // p2 is gone, but the mango is still alive
    std::cout << "  use_count: " << p1.use_count() << '\n';  // 1
    p1.reset();  // the last owner lets go: the mango is disposed
    std::cout << "  end of main5\n";
    return 0;
}

// =====================================================================================
// 6) make_unique and make_shared
// =====================================================================================
int main6() {
    std::unique_ptr<Fruit> u = std::make_unique<Fruit>("grape");  // no new, no delete
    std::shared_ptr<Fruit> s = std::make_shared<Fruit>("pear");
    std::weak_ptr<Fruit> w = s;
    std::cout << "  " << u->getName() << ", " << s->getName() << '\n';
    std::cout << "  s.use_count() with a weak_ptr: " << s.use_count() << '\n';  // still 1
    return 0;
}

// =====================================================================================
// 7) std::weak_ptr and circular dependencies
// =====================================================================================
class B;

class A {
public:
    std::shared_ptr<B> ptr_to_b;
    ~A() { std::cout << "  All A resources deallocated\n"; }
};

// Bad: B owns A, and A owns B ---> a cycle.
class BadB {
public:
    std::shared_ptr<class BadA> ptr_to_a;
    ~BadB() { std::cout << "  All BadB resources deallocated\n"; }
};
class BadA {
public:
    std::shared_ptr<BadB> ptr_to_b;
    ~BadA() { std::cout << "  All BadA resources deallocated\n"; }
};

// Good: B only observes A.
class B {
public:
    std::weak_ptr<A> ptr_to_a;
    ~B() { std::cout << "  All B resources deallocated\n"; }
};

int main7() {
    std::cout << " shared_ptr cycle (nothing is printed: leak!):\n";
    {
        auto a = std::make_shared<BadA>();
        auto b = std::make_shared<BadB>();
        a->ptr_to_b = b;
        b->ptr_to_a = a;
    }

    std::cout << " weak_ptr breaks the cycle:\n";
    {
        std::shared_ptr<A> a = std::make_shared<A>();
        std::shared_ptr<B> b = std::make_shared<B>();
        a->ptr_to_b = b;
        b->ptr_to_a = a;
        std::cout << "  a.use_count(): " << a.use_count() << '\n';  // 1: weak_ptr does not count

        if (std::shared_ptr<A> locked = b->ptr_to_a.lock()) {
            std::cout << "  b can still reach a through lock()\n";
        }
    }  // both destructors run
    return 0;
}

// =====================================================================================
// main: runs every example in order
// =====================================================================================
int main() {
    std::cout << "--- 1) The problem: resources have a lifetime ---\n";
    main1();
    std::cout << "--- 3) RAII ---\n";
    main3();
    std::cout << "--- 4) std::unique_ptr ---\n";
    main4();
    std::cout << "--- 5) std::shared_ptr ---\n";
    main5();
    std::cout << "--- 6) make_unique and make_shared ---\n";
    main6();
    std::cout << "--- 7) std::weak_ptr and circular dependencies ---\n";
    main7();
    // Sections 8 to 11 (building, libraries, make, CMake) are command-line topics:
    // see the notes at the top of this file.
    return 0;
}
