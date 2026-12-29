#include <algorithm>
#include <array>
#include <future>

#include "common/VulkanFixture.hpp"
#include "core/Transfer.hpp"

TEST_CASE_METHOD(
    tests::ComputeFixture,
    "Separate command pools support parallel recording",
    "[command]"
) {
    auto pool = ctx.createCommandPool();
    auto other = ctx.createCommandPool();
    auto worker = std::async(std::launch::async, [&] {
        auto cmd = other.allocate();
        cmd.begin({});
        cmd.end();
        return cmd;
    });
    auto batch = pool.allocate(2);
    REQUIRE(batch.size() == 2);
    batch[0].begin({});
    batch[0].end();
    auto recorded = worker.get();
    REQUIRE(pool.handle() != other.handle());
    REQUIRE(*recorded != *batch[0]);
    REQUIRE(*batch[0] != *batch[1]);
    REQUIRE_THROWS_AS((void)pool.allocate(0), std::invalid_argument);
    auto bulk = ctx.createCommandPool({});
    REQUIRE_THROWS_AS(vkc::CommandSlot(ctx, bulk), std::invalid_argument);
}

TEST_CASE_METHOD(
    tests::ComputeFixture,
    "Command slot recovers from aborted recording and rejects reentry",
    "[command]"
) {
    auto pool = ctx.createCommandPool();
    vkc::CommandSlot producer(ctx, pool);
    REQUIRE(producer.ready());
    REQUIRE_THROWS_AS(
        producer.submit([](auto&) { throw std::runtime_error("abort"); }),
        std::runtime_error
    );
    REQUIRE(producer.ready());
    producer.submit([&](auto&) {
        CHECK_FALSE(producer.trySubmit([](auto&) {}));
    });
    producer.wait();
}

TEST_CASE_METHOD(
    tests::ComputeFixture,
    "A semaphore makes producer writes visible to a second command slot",
    "[command][transfer]"
) {
    auto pool = ctx.createCommandPool();
    auto buffer = ctx.createBuffer(
        {16,
         vk::BufferUsageFlagBits::eTransferSrc |
             vk::BufferUsageFlagBits::eTransferDst}
    );
    auto output = ctx.createBuffer({buffer.size(), buffer.usage()});
    auto semaphore = ctx.device().createSemaphore({});
    const vk::SemaphoreSubmitInfo sync{
        .semaphore = *semaphore,
        .stageMask = vk::PipelineStageFlagBits2::eAllCommands
    };
    vkc::CommandSlot producer(ctx, pool);
    vkc::CommandSlot consumer(ctx, pool);
    auto fill = [&](auto& cmd) {
        cmd.fillBuffer(buffer.handle(), 0, 16, 0x23232323);
    };
    REQUIRE(producer.trySubmit(fill, {.signals = {&sync, 1}}));
    consumer.submit(
        [&](auto& cmd) {
            cmd.copyBuffer(
                buffer.handle(), output.handle(), vk::BufferCopy{0, 0, 16}
            );
        },
        {.waits = {&sync, 1}}
    );
    consumer.wait();
    producer.wait();
    std::array<uint8_t, 16> data{};
    vkc::readBufferSync(ctx, output, data);
    REQUIRE(std::ranges::all_of(data, [](auto n) { return n == 0x23; }));
}

TEST_CASE_METHOD(
    tests::ComputeFixture,
    "Command slot survives pool reset, repeated submission and move",
    "[command]"
) {
    auto pool = ctx.createCommandPool();
    vkc::CommandSlot producer(ctx, pool);
    producer.submit([](auto&) {});
    producer.wait();
    pool.reset();
    for (int i = 0; i < 32; ++i) {
        bool called = false;
        const bool submitted =
            producer.trySubmit([&](auto&) { called = true; });
        REQUIRE(called == submitted);
    }
    producer.submit([](auto&) {});
    producer.submit([](auto&) {});
    vkc::CommandSlot moved(std::move(producer));
    moved.wait();
    REQUIRE(moved.ready());
}

TEST_CASE_METHOD(
    tests::ComputeFixture,
    "Immediate submission propagates recording failures and remains usable",
    "[command]"
) {
    REQUIRE_THROWS_AS(
        ctx.submitAndWait([](auto&) {
            throw std::runtime_error("recording failure");
        }),
        std::runtime_error
    );
    REQUIRE_NOTHROW(ctx.submitAndWait([](auto&) {}));
}
