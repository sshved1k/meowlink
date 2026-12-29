// SPDX-License-Identifier: MPL-2.0

use servo::WebView;
use url::Url;

pub const HEIGHT: f32 = 48.0;

pub struct Navigation {
    address: String,
    current_url: Option<Url>,
    invalid_address: bool,
}

impl Navigation {
    pub fn new(url: &Url) -> Self {
        Self {
            address: url.to_string(),
            current_url: None,
            invalid_address: false,
        }
    }

    pub fn show(&mut self, ui: &mut egui::Ui, webview: &WebView) {
        let url = webview.url();
        if self.current_url != url {
            self.current_url = url;
            if let Some(url) = &self.current_url {
                self.address = url.to_string();
            }
            self.invalid_address = false;
        }

        let focus_address =
            ui.input_mut(|input| input.consume_key(egui::Modifiers::CTRL, egui::Key::L));
        egui::Panel::top("navigation")
            .exact_size(HEIGHT)
            .resizable(false)
            .frame(
                egui::Frame::new()
                    .fill(egui::Color32::from_rgb(28, 29, 34))
                    .inner_margin(egui::Margin::symmetric(12, 8)),
            )
            .show_inside(ui, |ui| {
                ui.spacing_mut().interact_size = egui::vec2(32.0, 30.0);
                ui.horizontal(|ui| {
                    if ui
                        .add_enabled(webview.can_go_back(), egui::Button::new("<"))
                        .on_hover_text("Back")
                        .clicked()
                    {
                        webview.go_back(1);
                    }
                    if ui
                        .add_enabled(webview.can_go_forward(), egui::Button::new(">"))
                        .on_hover_text("Forward")
                        .clicked()
                    {
                        webview.go_forward(1);
                    }
                    if ui.button("↻").on_hover_text("Reload").clicked() {
                        webview.reload();
                    }

                    let width = (ui.available_width() - 52.0).max(64.0);
                    let response = ui.add_sized(
                        [width, 30.0],
                        egui::TextEdit::singleline(&mut self.address)
                            .hint_text("Enter a web address"),
                    );
                    if response.changed() {
                        self.invalid_address = false;
                    }
                    if focus_address {
                        response.request_focus();
                        if let Some(mut state) = egui::TextEdit::load_state(ui.ctx(), response.id) {
                            state
                                .cursor
                                .set_char_range(Some(egui::text::CCursorRange::two(
                                    egui::text::CCursor::new(0),
                                    egui::text::CCursor::new(self.address.chars().count()),
                                )));
                            egui::TextEdit::store_state(ui.ctx(), response.id, state);
                        }
                    }
                    let enter = (response.has_focus() || response.lost_focus())
                        && ui.input(|input| input.key_pressed(egui::Key::Enter));
                    let go = ui.button("Go").clicked();
                    if enter || go {
                        let address = self.address.trim();
                        let parsed = if address.contains("://") {
                            Url::parse(address)
                        } else {
                            Url::parse(&format!("https://{address}"))
                        };
                        match parsed {
                            Ok(url)
                                if matches!(url.scheme(), "http" | "https")
                                    && url.host().is_some() =>
                            {
                                self.address = url.to_string();
                                self.invalid_address = false;
                                response.surrender_focus();
                                webview.load(url);
                            }
                            _ => {
                                self.invalid_address = true;
                                response.request_focus();
                            }
                        }
                    }
                    if self.invalid_address {
                        response
                            .clone()
                            .on_hover_text("Enter a valid HTTP or HTTPS address");
                        ui.painter().rect_stroke(
                            response.rect,
                            4.0,
                            egui::Stroke::new(1.0_f32, egui::Color32::LIGHT_RED),
                            egui::StrokeKind::Inside,
                        );
                    }
                });
            });
    }
}
