#ifndef MINIRV_KERNEL_BUILD_HELPER_H
#define MINIRV_KERNEL_BUILD_HELPER_H

/*
 * 过渡性内核编译辅助头文件。
 *
 * 提供当前成员 A 尚未实现的 struct 完整定义，仅用于编译检查。
 * 当 A 完成 kernel/core/ 实现后，移除此文件并改为包含 A 的实际头文件。
 *
 * 此文件不提供任何函数实现，只提供类型定义。
 * 不得被生产代码或测试代码直接 #include。
 * 仅通过顶层 Makefile 的 -include 在 kernel 编译检查中使用。
 */

/* 自旋锁：A 的 kernel/core/sync/ 尚未实现，提供最小定义用于编译 */
struct spinlock {
    int __transitional_locked;
    const char *__transitional_name;
};

/* 地址空间：A 的 kernel/core/vm/ 尚未实现，提供最小定义用于编译 */
struct address_space {
    int __transitional_dummy;
};

#endif
