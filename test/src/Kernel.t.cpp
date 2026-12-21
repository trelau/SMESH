#define CATCH_CONFIG_MAIN

#include <catch2/catch.hpp>

#include <LocalTraceBufferPool.hxx>
#include <smIdType.hxx>
#include <utilities.h>

#include <chrono>
#include <thread>

// SALOME prints its messages from a separate thread. On Windows that thread
// runs on the pthread stand-in of this repository, extra/pthread. The thread
// is joined when the program exits, so this test also fails if that hangs.
TEST_CASE("Messages are printed by the trace thread.", "[Kernel]") {

	INFOS("A message from the test.");

	// The trace thread takes the message out of the buffer.
	LocalTraceBufferPool* pool = LocalTraceBufferPool::instance();
	for (int i = 0; i < 500 && pool->toCollect() > 0; ++i)
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	REQUIRE(pool->toCollect() == 0);
}

// SMESH_USE_64BIT_IDS of the CMake package must say what the headers do.
TEST_CASE("The package says how wide the IDs of a mesh are.", "[Kernel]") {

	REQUIRE(sizeof(smIdType) == (EXPECT_64BIT_IDS ? 8 : 4));
}
