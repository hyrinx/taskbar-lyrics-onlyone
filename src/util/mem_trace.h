#pragma once

// 临时诊断：设置环境变量 LYRICS_MEM_TRACE=1 后，在启动各阶段与固定间隔记录
// 进程私有提交、工作集、线程与句柄数量到 %TEMP%\lyrics-mem-trace-<pid>.log。
// 未设置环境变量时所有函数立即返回，不改变发布行为。
namespace mem_trace {

void mark(const wchar_t* label);
void startSampler(unsigned intervalMs, unsigned durationMs);

} // namespace mem_trace
