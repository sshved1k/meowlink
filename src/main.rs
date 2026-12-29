// SPDX-License-Identifier: MPL-2.0

use std::{error::Error, rc::Rc, sync::Arc, time::Instant};

use egui_glow::EguiGlow;
use euclid::{
    Scale,
    default::{Point2D, Rect, Size2D},
};
use servo::{
    DevicePoint, EventLoopWaker, InputEvent, LoadStatus, Modifiers, MouseButton, MouseButtonAction,
    MouseButtonEvent, MouseMoveEvent, OffscreenRenderingContext, RenderingContext, Servo,
    ServoBuilder, WebView, WebViewBuilder, WebViewDelegate, WheelDelta, WheelEvent, WheelMode,
    WindowRenderingContext,
};
use url::Url;
use winit::{
    application::ApplicationHandler,
    dpi::{LogicalSize, PhysicalSize},
    event::{
        ElementState, MouseButton as WindowMouseButton, MouseScrollDelta, StartCause, WindowEvent,
    },
    event_loop::{ActiveEventLoop, ControlFlow, EventLoop, EventLoopProxy},
    raw_window_handle::{HasDisplayHandle, HasWindowHandle},
    window::{Window, WindowId},
};

const START_URL: &str = "https://example.com/";
mod navigation;

enum AppEvent {
    Servo,
    RepaintAt(Instant),
}

#[derive(Clone)]
struct Waker(EventLoopProxy<AppEvent>);

impl EventLoopWaker for Waker {
    fn clone_box(&self) -> Box<dyn EventLoopWaker> {
        Box::new(self.clone())
    }

    fn wake(&self) {
        let _ = self.0.send_event(AppEvent::Servo);
    }
}

struct PageDelegate(Rc<Window>);

impl WebViewDelegate for PageDelegate {
    fn notify_new_frame_ready(&self, _: WebView) {
        self.0.request_redraw();
    }

    fn notify_url_changed(&self, _: WebView, _: Url) {
        self.0.request_redraw();
    }

    fn notify_history_changed(&self, _: WebView, _: Vec<Url>, _: usize) {
        self.0.request_redraw();
    }

    fn notify_page_title_changed(&self, _: WebView, title: Option<String>) {
        match title {
            Some(title) if !title.is_empty() => self.0.set_title(&format!("{title} - Meowlink")),
            _ => self.0.set_title("Meowlink"),
        }
    }

    fn notify_load_status_changed(&self, webview: WebView, status: LoadStatus) {
        if status == LoadStatus::Complete {
            if let Some(url) = webview.url() {
                println!("Loaded: {url}");
            }
        }
    }

    fn notify_crashed(&self, _: WebView, reason: String, _: Option<String>) {
        eprintln!("Servo page crashed: {reason}");
    }
}

struct BrowserWindow {
    webview: WebView,
    servo: Servo,
    page_context: Rc<OffscreenRenderingContext>,
    rendering_context: Rc<WindowRenderingContext>,
    gui: EguiGlow,
    navigation: navigation::Navigation,
    window: Rc<Window>,
    cursor: DevicePoint,
}

impl BrowserWindow {
    fn toolbar_height(&self) -> u32 {
        (navigation::HEIGHT * self.window.scale_factor() as f32).round() as u32
    }

    fn page_size(&self) -> PhysicalSize<u32> {
        let size = self.window.inner_size();
        PhysicalSize::new(
            size.width.max(1),
            size.height.saturating_sub(self.toolbar_height()).max(1),
        )
    }

    fn page_cursor(&self) -> DevicePoint {
        DevicePoint::new(self.cursor.x, self.cursor.y - self.toolbar_height() as f32)
    }

    fn redraw(&mut self) {
        let size = self.window.inner_size();
        if size.width == 0 || size.height == 0 || size.height <= self.toolbar_height() {
            return;
        }
        let page_size = self.page_size();
        if self.page_context.size() != page_size {
            self.webview.resize(page_size);
        }
        self.webview.paint();
        let callback = self.page_context.render_to_parent_callback().map(|blit| {
            Arc::new(egui_glow::CallbackFn::new(move |info, painter| {
                let viewport = info.viewport_in_pixels();
                blit(
                    painter.gl(),
                    Rect::new(
                        Point2D::new(viewport.left_px, viewport.from_bottom_px),
                        Size2D::new(viewport.width_px, viewport.height_px),
                    ),
                );
            }))
        });
        self.gui.run(&self.window, |ui| {
            self.navigation.show(ui, &self.webview);
            egui::CentralPanel::default()
                .frame(egui::Frame::NONE)
                .show_inside(ui, |ui| {
                    if let Some(callback) = &callback {
                        ui.painter().add(egui::PaintCallback {
                            rect: ui.available_rect_before_wrap(),
                            callback: callback.clone(),
                        });
                    }
                });
        });
        self.rendering_context.prepare_for_rendering();
        self.gui.paint(&self.window);
        self.rendering_context.present();
    }
}

struct App {
    waker: Waker,
    start_url: Url,
    browser: Option<BrowserWindow>,
    next_repaint: Option<Instant>,
}

impl ApplicationHandler<AppEvent> for App {
    fn new_events(&mut self, event_loop: &ActiveEventLoop, _: StartCause) {
        if self
            .next_repaint
            .is_some_and(|deadline| deadline <= Instant::now())
        {
            self.next_repaint = None;
            event_loop.set_control_flow(ControlFlow::Wait);
            if let Some(browser) = &self.browser {
                browser.window.request_redraw();
            }
        }
    }
    fn resumed(&mut self, event_loop: &ActiveEventLoop) {
        if self.browser.is_some() {
            return;
        }

        let window = Rc::new(
            event_loop
                .create_window(
                    Window::default_attributes()
                        .with_title("Meowlink")
                        .with_min_inner_size(LogicalSize::new(480, 240))
                        .with_inner_size(LogicalSize::new(1100, 750)),
                )
                .expect("Failed to create Meowlink window"),
        );

        let rendering_context = Rc::new(
            WindowRenderingContext::new(
                event_loop
                    .display_handle()
                    .expect("Failed to get display handle"),
                window.window_handle().expect("Failed to get window handle"),
                window.inner_size(),
            )
            .expect("Failed to create Servo rendering context"),
        );
        rendering_context
            .make_current()
            .expect("Failed to activate Servo rendering context");

        let servo = ServoBuilder::default()
            .event_loop_waker(Box::new(self.waker.clone()))
            .build();
        servo.setup_logging();

        let gui = EguiGlow::new(
            event_loop,
            rendering_context.glow_gl_api(),
            None,
            Some(window.scale_factor() as f32),
            false,
        );
        gui.egui_ctx.set_visuals(egui::Visuals::dark());
        let repaint_window = self.waker.0.clone();
        gui.egui_ctx.set_request_repaint_callback(move |info| {
            if let Some(when) = Instant::now().checked_add(info.delay) {
                let _ = repaint_window.send_event(AppEvent::RepaintAt(when));
            }
        });
        let size = window.inner_size();
        let toolbar_height = (navigation::HEIGHT * window.scale_factor() as f32).round() as u32;
        let page_context = Rc::new(rendering_context.offscreen_context(PhysicalSize::new(
            size.width,
            size.height.saturating_sub(toolbar_height).max(1),
        )));
        let webview = WebViewBuilder::new(&servo, page_context.clone())
            .url(self.start_url.clone())
            .hidpi_scale_factor(Scale::new(window.scale_factor() as f32))
            .delegate(Rc::new(PageDelegate(window.clone())))
            .build();

        self.browser = Some(BrowserWindow {
            webview,
            servo,
            page_context,
            rendering_context,
            gui,
            navigation: navigation::Navigation::new(&self.start_url),
            window,
            cursor: DevicePoint::default(),
        });
    }

    fn user_event(&mut self, event_loop: &ActiveEventLoop, event: AppEvent) {
        if let Some(browser) = &self.browser {
            match event {
                AppEvent::Servo => browser.servo.spin_event_loop(),
                AppEvent::RepaintAt(when) if when <= Instant::now() => {
                    browser.window.request_redraw()
                }
                AppEvent::RepaintAt(when) => {
                    let deadline = self
                        .next_repaint
                        .map_or(when, |previous| previous.min(when));
                    self.next_repaint = Some(deadline);
                    event_loop.set_control_flow(ControlFlow::WaitUntil(deadline));
                }
            }
        }
    }

    fn window_event(&mut self, event_loop: &ActiveEventLoop, id: WindowId, event: WindowEvent) {
        let Some(browser) = &mut self.browser else {
            return;
        };
        if browser.window.id() != id {
            return;
        }

        let gui_event = browser.gui.on_window_event(&browser.window, &event);
        if gui_event.repaint {
            browser.window.request_redraw();
        }

        match event {
            WindowEvent::CloseRequested => {
                browser.gui.destroy();
                event_loop.exit();
            }
            WindowEvent::RedrawRequested => {
                browser.redraw();
            }
            WindowEvent::Resized(size) if size.width > 0 && size.height > 0 => {
                browser.rendering_context.resize(size);
                browser.webview.resize(browser.page_size());
                browser.window.request_redraw();
            }
            WindowEvent::ScaleFactorChanged { scale_factor, .. } => {
                browser
                    .webview
                    .set_hidpi_scale_factor(Scale::new(scale_factor as f32));
            }
            WindowEvent::CursorMoved { position, .. } => {
                browser.cursor = DevicePoint::new(position.x as f32, position.y as f32);
                if browser.cursor.y < browser.toolbar_height() as f32 {
                    return;
                }
                browser
                    .webview
                    .notify_input_event(InputEvent::MouseMove(MouseMoveEvent::new(
                        browser.page_cursor().into(),
                    )));
            }
            WindowEvent::MouseInput { state, button, .. } => {
                if browser.cursor.y < browser.toolbar_height() as f32 {
                    return;
                }
                let action = match state {
                    ElementState::Pressed => MouseButtonAction::Down,
                    ElementState::Released => MouseButtonAction::Up,
                };
                let button = match button {
                    WindowMouseButton::Left => MouseButton::Primary,
                    WindowMouseButton::Middle => MouseButton::Auxiliary,
                    WindowMouseButton::Right => MouseButton::Secondary,
                    WindowMouseButton::Back => MouseButton::Back,
                    WindowMouseButton::Forward => MouseButton::Forward,
                    WindowMouseButton::Other(button) => MouseButton::Other(button),
                };
                browser
                    .webview
                    .notify_input_event(InputEvent::MouseButton(MouseButtonEvent::new(
                        action,
                        button,
                        browser.page_cursor().into(),
                    )));
            }
            WindowEvent::MouseWheel { delta, .. } => {
                if browser.cursor.y < browser.toolbar_height() as f32 {
                    return;
                }
                let (x, y, mode) = match delta {
                    MouseScrollDelta::LineDelta(x, y) => {
                        let pixels_per_line = 40.0 * browser.window.scale_factor();
                        (
                            x as f64 * pixels_per_line,
                            y as f64 * pixels_per_line,
                            WheelMode::DeltaPixel,
                        )
                    }
                    MouseScrollDelta::PixelDelta(position) => {
                        (position.x, position.y, WheelMode::DeltaPixel)
                    }
                };
                browser
                    .webview
                    .notify_input_event(InputEvent::Wheel(WheelEvent::new(
                        WheelDelta { x, y, z: 0.0, mode },
                        browser.page_cursor().into(),
                        Modifiers::default(),
                    )));
            }
            _ => {}
        }

        browser.servo.spin_event_loop();
    }
}

fn main() -> Result<(), Box<dyn Error>> {
    rustls::crypto::aws_lc_rs::default_provider()
        .install_default()
        .expect("Failed to initialize HTTPS crypto provider");

    let start_url = Url::parse(
        &std::env::args()
            .nth(1)
            .unwrap_or_else(|| START_URL.to_owned()),
    )?;
    let event_loop = EventLoop::with_user_event().build()?;
    let mut app = App {
        waker: Waker(event_loop.create_proxy()),
        start_url,
        browser: None,
        next_repaint: None,
    };

    event_loop.run_app(&mut app)?;
    Ok(())
}
