# mata-length-demo 总结

目的：快速验证 libMATA 的正则→自动机能力，并观察可提炼的长度约束形态，为后续在理论引理中接入做好准备。

实现要点
- 使用 `mata::nfa::builder::create_from_regex` 直接从正则构造 NFA。
- 通过 `delta.state_post(state)` 遍历出边，`symbol == EPSILON` 记作长度 0，其余长度 1。
- BFS 枚举接受串长度到上界，收集长度集合。
- 尾部差分求 gcd 的启发式推测 `(base, period)`，展示可能的模约束；不过只作示意，未严格计算半线性例外集。
- 代码独立在 `test/mata_length_demo.cpp`，仅在 `-DBUILD_MATA_TESTS=ON` 时编译。

下一步可做
1. 替换启发式为正式的“半线性集”推导：SCC + 周期 gcd + 有限例外，必要时引入上界截断。
2. 写单元测试覆盖常见模式（常量、并、串接、Kleene 星、互质周期）。
3. 将推导模块抽象成库接口供 `LengthProcessor` 新版本调用，避免重复遍历。
4. 评估性能：大正则时状态爆炸与长度枚举上界的折衷。

基础设施变更
- 顶层增加 `BUILD_REGSPLIT_TESTS` 开关，debug 子目录集中管理；`BUILD_MATA_TESTS` 控制 mata demo。
