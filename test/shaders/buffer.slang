[[vk_binding(0, 0)]]
RWStructuredBuffer<uint> outputData;

[[vk::constant_id(7)]]
const uint factor = 1;

[[numthreads(8, 1, 1)]]
[[shader("compute")]]
void main(uint3 id: SV_DispatchThreadID) {
    outputData[id.x] = id.x * factor;
}
