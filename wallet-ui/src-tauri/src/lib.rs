#[cfg_attr(mobile, tauri::mobile_entry_point)]
pub fn run() {
  let mut node_process = std::process::Command::new("../../build/src/cli/Debug/blockcore_node.exe")
      .spawn()
      .ok(); // ok() turns Result into Option, ignoring failures for now (e.g. if path is wrong)

  tauri::Builder::default()
    .setup(|app| {
      if cfg!(debug_assertions) {
        app.handle().plugin(
          tauri_plugin_log::Builder::default()
            .level(log::LevelFilter::Info)
            .build(),
        )?;
      }
      Ok(())
    })
    .run(tauri::generate_context!())
    .expect("error while running tauri application");

  // Cleanup node process when Tauri exits
  if let Some(mut child) = node_process {
      let _ = child.kill();
      let _ = child.wait();
  }
}
