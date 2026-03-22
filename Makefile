gobang:gobang.cc
	g++ -g -o $@ $^ -std=c++17 -L/usr/lib/x86_64-linux-gnu/ -lmysqlclient -ljsoncpp -lpthread -lhiredis -lredis++
.PHONY:clean
clean:
	rm -f gobang