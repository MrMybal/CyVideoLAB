#pragma once

#include <cyvideolab/ui/forensic_view.hpp>
#include <SDL3/SDL.h>

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace desktop {

template<class Frame>
class FrameQueue {
public:
    explicit FrameQueue(std::size_t capacity) : capacity_(capacity) {}

    bool push(Frame value, std::stop_token stop) {
        std::unique_lock lock(mutex_);
        if (!space_.wait(lock, stop, [&] { return frames_.size() < capacity_; }) || stop.stop_requested()) {
            return false;
        }
        frames_.push_back(std::move(value));
        return true;
    }

    std::optional<Frame> take(double deadline) {
        std::lock_guard lock(mutex_);
        if (frames_.empty() || frames_.front().time > deadline) {
            return {};
        }
        auto value = std::move(frames_.front());
        frames_.pop_front();
        space_.notify_one();
        return value;
    }

    void finish(std::string error = {}) {
        std::lock_guard lock(mutex_);
        done_ = true;
        error_ = std::move(error);
    }

    [[nodiscard]] bool drained() const {
        std::lock_guard lock(mutex_);
        return done_ && frames_.empty();
    }

    [[nodiscard]] std::string error() const {
        std::lock_guard lock(mutex_);
        return error_;
    }

    // Call after the corresponding producer has joined.
    void reset() {
        std::lock_guard lock(mutex_);
        frames_.clear();
        done_ = false;
        error_.clear();
    }

private:
    std::size_t capacity_;
    mutable std::mutex mutex_;
    std::condition_variable_any space_;
    std::deque<Frame> frames_;
    bool done_{};
    std::string error_;
};

class Player final : public cyvideolab::ui::Playback {
public:
    Player(SDL_Renderer* renderer, bool audio_available);
    ~Player() override;

    void open(std::filesystem::path file, cyvideolab::MediaInfo media);
    bool select_video(int index) override;
    void tick(double seconds);
    void step(int direction) override;
    void jump_to_presentation(double seconds) override;
    void show_frame_before(double presentation) override;

    [[nodiscard]] cyui::MediaSnapshot snapshot() const override;
    void play(bool value) override;
    void seek(double seconds) override;
    void volume(float value) override;
    void mute(bool value) override;

    [[nodiscard]] const std::filesystem::path& file() const noexcept { return file_; }
    [[nodiscard]] const cyvideolab::MediaInfo* media_info() const noexcept override { return &media_; }
    [[nodiscard]] double origin() const noexcept override { return origin_; }
    [[nodiscard]] int video_index() const noexcept override { return video_index_; }
    [[nodiscard]] std::optional<double> frame_presentation() const noexcept override { return frame_time_; }
    [[nodiscard]] bool has_audio() const noexcept override { return audio_index_.has_value(); }
    [[nodiscard]] const std::string& audio_error() const noexcept { return audio_error_; }
    [[nodiscard]] std::string frame_details() const override;
    // 'I', 'P', 'B', '?' for the displayed frame, 0 when none.
    [[nodiscard]] char frame_type() const noexcept { return frame_time_ ? frame_type_ : 0; }
    [[nodiscard]] bool frame_key() const noexcept { return frame_key_; }
    void seek_relative(double seconds);
    // Writes the displayed decoded frame, at its decoded resolution, as PNG (or BMP for a .bmp name).
    void save_frame(const std::filesystem::path& file) const;

private:
    struct Image {
        double time{};
        int width{}, height{}, stride{};
        char type{'?'};
        bool key{};
        std::vector<std::uint8_t> pixels;
    };

    struct Audio {
        double time{};
        int rate{}, channels{};
        std::vector<float> samples;
    };

    void stop_video();
    void stop_audio();
    void start_audio(double time);
    void pump_audio();
    void show(Image image);
    void synchronize_audio();

    SDL_Renderer* renderer_{};
    SDL_Texture* texture_{};
    SDL_AudioStream* audio_output_{};
    bool audio_available_{};
    bool audio_resumed_{};
    int audio_rate_{}, audio_channels_{};
    double audio_cursor_{};
    std::optional<Audio> pending_audio_;
    FrameQueue<Image> video_queue_{8};
    FrameQueue<Audio> audio_queue_{64};
    std::jthread video_worker_, audio_worker_;
    std::filesystem::path file_;
    cyvideolab::MediaInfo media_;
    int video_index_{-1};
    std::optional<int> audio_index_;
    std::optional<double> frame_time_;
    int frame_width_{}, frame_height_{};
    char frame_type_{'?'};
    bool frame_key_{};
    Image last_image_;
    double origin_{}, duration_{}, position_{}, nominal_frame_duration_{.04};
    float volume_{1};
    bool playing_{}, muted_{}, waiting_{}, step_forward_{}, snap_to_frame_{};
    std::string video_error_, audio_error_;
};

} // namespace desktop
