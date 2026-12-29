// SPDX-License-Identifier: MPL-2.0

use std::{error::Error, rc::Rc};

use euclid::Scale;
use servo::{
    DevicePoint, EventLoopWaker, InputEvent, LoadStatus, Modifiers, MouseButton, MouseButtonAction,
    MouseButtonEvent, MouseMoveEvent, RenderingContext, Servo, ServoBuilder, WebView,
    WebViewBuilder, WebViewDelegate, WheelDelta, WheelEvent, WheelMode, WindowRenderingContext,
};
use url::Url;
use winit::{
    application::ApplicationHandler,
    dpi::LogicalSize,
    event::{ElementState, MouseButton as WindowMouseButton, MouseScrollDelta, WindowEvent},
    event_loop::{ActiveEventLoop, EventLoop, EventLoopProxy},
    raw_window_handle::{HasDisplayHandle, HasWindowHandle},
    window::{Window, WindowId},
};

const START_URL: &str = "https://example.com/";

#[derive(Clone)]
struct Waker(EventLoopProxy<()>);

impl EventLoopWaker for Waker {
    fn clone_box(&self) -> Box<dyn EventLoopWaker> {
        Box::new(self.clone())
    }

    fn wake(&self) {
        let _ = self.0.send_event(());
    }
}

struct PageDelegate(Rc<Window>);

impl WebViewDelegate for PageDelegate {
    fn notify_new_frame_ready(&self, _: WebView) {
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
    rendering_context: Rc<WindowRenderingContext>,
    window: Rc<Window>,
    cursor: DevicePoint,
}

struct App {
    waker: Waker,
    start_url: Url,
    browser: Option<BrowserWindow>,
}

impl ApplicationHandler<()> for App {
    fn resumed(&mut self, event_loop: &ActiveEventLoop) {
        if self.browser.is_some() {
            return;
        }

        let window = Rc::new(
            event_loop
                .create_window(
                    Window::default_attributes()
                        .with_title("Meowlink")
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

        let webview = WebViewBuilder::new(&servo, rendering_context.clone())
            .url(self.start_url.clone())
            .hidpi_scale_factor(Scale::new(window.scale_factor() as f32))
            .delegate(Rc::new(PageDelegate(window.clone())))
            .build();

        self.browser = Some(BrowserWindow {
            webview,
            servo,
            rendering_context,
            window,
            cursor: DevicePoint::default(),
        });
    }

    fn user_event(&mut self, _: &ActiveEventLoop, _: ()) {
        if let Some(browser) = &self.browser {
            browser.servo.spin_event_loop();
        }
    }

    fn window_event(&mut self, event_loop: &ActiveEventLoop, id: WindowId, event: WindowEvent) {
        let Some(browser) = &mut self.browser else {
            return;
        };
        if browser.window.id() != id {
            return;
        }

        match event {
            WindowEvent::CloseRequested => event_loop.exit(),
            WindowEvent::RedrawRequested => {
                browser.webview.paint();
                browser.rendering_context.present();
            }
            WindowEvent::Resized(size) if size.width > 0 && size.height > 0 => {
                browser.webview.resize(size);
                browser.window.request_redraw();
            }
            WindowEvent::ScaleFactorChanged { scale_factor, .. } => {
                browser
                    .webview
                    .set_hidpi_scale_factor(Scale::new(scale_factor as f32));
            }
            WindowEvent::CursorMoved { position, .. } => {
                browser.cursor = DevicePoint::new(position.x as f32, position.y as f32);
                browser
                    .webview
                    .notify_input_event(InputEvent::MouseMove(MouseMoveEvent::new(
                        browser.cursor.into(),
                    )));
            }
            WindowEvent::MouseInput { state, button, .. } => {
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
                        browser.cursor.into(),
                    )));
            }
            WindowEvent::MouseWheel { delta, .. } => {
                let (x, y, mode) = match delta {
                    MouseScrollDelta::LineDelta(x, y) => (x as f64, y as f64, WheelMode::DeltaLine),
                    MouseScrollDelta::PixelDelta(position) => {
                        (position.x, position.y, WheelMode::DeltaPixel)
                    }
                };
                browser
                    .webview
                    .notify_input_event(InputEvent::Wheel(WheelEvent::new(
                        WheelDelta { x, y, z: 0.0, mode },
                        browser.cursor.into(),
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
    };

    event_loop.run_app(&mut app)?;
    Ok(())
}
