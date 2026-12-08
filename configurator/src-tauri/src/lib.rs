#[cfg_attr(mobile, tauri::mobile_entry_point)]
pub fn run() {
    tauri::Builder::default()
        // The controller sends no CORS headers; the HTTP plugin makes its requests natively
        .plugin(tauri_plugin_http::init())
        .run(tauri::generate_context!())
        .expect("error while running the Domotech configurator");
}
