// SPDX-License-Identifier: GPL-2.0

//! 一個最小的 Rust for Linux 核心模組(以 Linux 6.8 實測;較新版本見教材說明)。
use kernel::prelude::*;

module! {
    type: MyModule,
    name: "myos_rust_hello",
    author: "your name",
    description: "My first Rust kernel module",
    license: "GPL",
}

struct MyModule;

impl kernel::Module for MyModule {
    fn init(_module: &'static ThisModule) -> Result<Self> {
        pr_info!("myos-rust: loaded! (safer than C)\n");   // 對照 C 的 pr_info
        Ok(MyModule)
    }
}

impl Drop for MyModule {
    fn drop(&mut self) {
        pr_info!("myos-rust: unloaded.\n");                // 對照 C 的 module_exit
    }
}
