#include "portaudio.h"
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <atomic>
#include <cstdint>
#include <iostream>
#include <cmath>
#include <SFML/Graphics.hpp>
#include <unordered_map>

constexpr float TWO_PI = 6.28318530717958647692f;

#define SAMPLE_RATE (44100)

constexpr float ENVELOPE_ATTACK_INCREMENT = 150.0f/SAMPLE_RATE;
constexpr float ENVELOPE_DECAY_INCREMENT = 12.5f/SAMPLE_RATE;
constexpr float ENVELOPE_RELEASE_INCREMENT = 6.67f/SAMPLE_RATE;

// To track the stages of envelope
enum envelopeStage {
    IDLE,
    ATTACK,
    DECAY,
    SUSTAIN,
    RELEASE,
};

// Types of note events
enum keyboardEvent {
    PRESSED,
    RELEASED,
};

typedef struct {
    keyboardEvent keyEvent;
    char noteID;
}
noteEvent;


// This struct will represent a single voice
typedef struct {
    char id;
    double phase;
    double phaseIncrement;
    float frequency;
    float envelope;
    envelopeStage stage;
}
Voice;

// Get scancode mapping
std::unordered_map<sf::Keyboard::Scancode, char> scanCodeMap = {
    {sf::Keyboard::Scancode::A,'A'},
    {sf::Keyboard::Scancode::B,'B'},
    {sf::Keyboard::Scancode::C,'C'},
    {sf::Keyboard::Scancode::D,'D'},
    {sf::Keyboard::Scancode::E,'E'},
    {sf::Keyboard::Scancode::F,'F'},
    {sf::Keyboard::Scancode::G,'G'},
    {sf::Keyboard::Scancode::H,'H'},
    {sf::Keyboard::Scancode::I,'I'},
    {sf::Keyboard::Scancode::J,'J'},
    {sf::Keyboard::Scancode::K,'K'},
    {sf::Keyboard::Scancode::L,'L'},
    {sf::Keyboard::Scancode::M,'M'},
    {sf::Keyboard::Scancode::N,'N'},
    {sf::Keyboard::Scancode::O,'O'},
    {sf::Keyboard::Scancode::P,'P'},
    {sf::Keyboard::Scancode::Q,'Q'},
    {sf::Keyboard::Scancode::R,'R'},
    {sf::Keyboard::Scancode::S,'S'},
    {sf::Keyboard::Scancode::T,'T'},
    {sf::Keyboard::Scancode::U,'U'},
    {sf::Keyboard::Scancode::V,'V'},
    {sf::Keyboard::Scancode::W,'W'},
    {sf::Keyboard::Scancode::X,'X'},
    {sf::Keyboard::Scancode::Y,'Y'},
    {sf::Keyboard::Scancode::Z,'Z'},

};

// Get frequency of notes
std::unordered_map<char, float> notes = {
    {'A',261.6256f}, // C4
    {'W',277.1826f}, // C#4
    {'S',293.6648f}, // D4
    {'E',311.1270f}, // D4
    {'D',329.6276f}, // E4
    {'F',349.2282f}, // F4
    {'T',369.9944f}, // F#4
    {'G',391.9954f}, // G4
    {'Y',415.3047f}, // G#4
    {'H',440.0000f}, // A5
    {'U',466.1638f}, // A#5
    {'J',493.8833f}, // B5
    {'K',523.2511f}, // C5
};


// Create a event queue to transfer info from UI to Audio thread
noteEvent noteEvents[64];
std::atomic_uint8_t mainWrite;
std::atomic_uint8_t audioRead;

uint8_t get_next_noteEvent_position(uint8_t index) {
    // if the position is at the end of the array, it should return to start
    if (index == 63)
        return 0;
    // if not at end, then go one forward
    return index + 1;
}

// Create a array of 16 voices
Voice harmony[16] {};
std::atomic<float> volume;
std::atomic<int> octave_shift = 0;

// Adds a note when a new note is pressed
int note_press(char note) {
    for (int i=0; i<16; i++) {
        Voice& currentVoice = harmony[i];
        if (currentVoice.stage == envelopeStage::IDLE) {
            currentVoice.id = note;
            currentVoice.frequency = notes[note]*std::pow(2.0f,octave_shift);
            currentVoice.phase = 0;
            currentVoice.phaseIncrement = currentVoice.frequency/SAMPLE_RATE;
            currentVoice.envelope = 0.0f;
            currentVoice.stage = envelopeStage::ATTACK;
            return 0;
        }
    }
    return 0;
}

// Removes the note when the note is released
int note_release(char note) {
    for (int i=0; i<16; i++) {
        Voice& currentVoice = harmony[i];
        if (currentVoice.id == note) {
            currentVoice.stage = envelopeStage::RELEASE;
        }
    }
    return 0;
}

// a function for getting a sin wave
inline float getSineSample(double phase,float envelope) {
    return envelope*std::sin(TWO_PI * phase);
}

// this function is responsible for making the sound wave that is being streamed to the buffer
static int MakeSound(const void *inputBuffer,
    void *outputBuffer,
    unsigned long framesPerBuffer,
    const PaStreamCallbackTimeInfo* timeInfo,
    PaStreamCallbackFlags statusflags,
    void *data)
{
    float *out = (float*)outputBuffer;
    unsigned int i;
    (void) inputBuffer;
    (void) timeInfo;
    (void) statusflags;

    uint8_t currentRead = audioRead;
    while (mainWrite != currentRead) {
        noteEvent event = noteEvents[currentRead];
        if (event.keyEvent == keyboardEvent::PRESSED) {
            note_press(event.noteID);
        }
        else if (event.keyEvent == keyboardEvent::RELEASED) {
            note_release(event.noteID);
        }
        currentRead = get_next_noteEvent_position(currentRead);
        audioRead = currentRead;
    }

    // for each frame that the buffer expects to receive at ones (256 by default)
    for( i=0; i < framesPerBuffer; i++ )
    {
        float harmony_sum = 0;
        float max_volume = 0;
        // get the current values for the wave
        for (int j=0; j < 16; j++) {
            Voice& currentVoice = harmony[j];
            if ( currentVoice.stage != envelopeStage::IDLE) {
                harmony_sum += getSineSample(currentVoice.phase,currentVoice.envelope);
                currentVoice.phase += currentVoice.phaseIncrement;
                if (currentVoice.envelope > max_volume)
                    max_volume = currentVoice.envelope;
                if (currentVoice.phase > 1) {
                    currentVoice.phase -= 1;
                }

                if ( currentVoice.stage == envelopeStage::ATTACK) {
                    currentVoice.envelope += ENVELOPE_ATTACK_INCREMENT;
                    if (currentVoice.envelope >= 1.0f) {
                        currentVoice.envelope = 1.0f;
                        currentVoice.stage = envelopeStage::DECAY;
                    }
                }
                else if (currentVoice.stage == envelopeStage::DECAY) {
                    currentVoice.envelope -= ENVELOPE_DECAY_INCREMENT;
                    if (currentVoice.envelope <=0.7f) {
                        currentVoice.stage = envelopeStage::SUSTAIN;
                    }
                }
                else if (currentVoice.stage == envelopeStage::RELEASE) {
                    currentVoice.envelope -= ENVELOPE_RELEASE_INCREMENT;
                    if (currentVoice.envelope <= 0) {
                        currentVoice.envelope = 0;
                        currentVoice.stage = envelopeStage::IDLE;
                        currentVoice.frequency = 0;
                        currentVoice.id = '\0';
                        currentVoice.phase = 0;
                        currentVoice.phaseIncrement = 0.0f;
                    }
                }
            }
        }
        volume = max_volume;

        float sound;

        sound = harmony_sum*0.25f;
        if (sound > 1)
            sound = 1;
        else if (sound < -1)
            sound = -1;

        // send the value as stereo to the output buffer
        *out++ = sound;
        *out++ = sound;

    }

    return paContinue;
}




// this function will initialize everything needed from PortAudio and be ready to play sound
int init_portaudio(PaStream*& stream) {

    // sets up api's so they are ready to be used
    PaError err = Pa_Initialize();
    if ( err != paNoError ) {
        std::cout << "PortAudio stream error: " << Pa_GetErrorText(err) << "\n";
        return 1;
    }



    // open a stream that initially sends zero values to the buffer
    err = Pa_OpenDefaultStream( &stream,
        0, //no input channels
        2, //stereo output
        paFloat32, //32 bit floating point output
        SAMPLE_RATE,
        256, // frames per buffer,
        MakeSound, //callback function
        nullptr );
    if ( err != paNoError) goto error;


    err = Pa_StartStream( stream );
    if( err != paNoError ) goto error;

    return 0;

    error:
        std::cout << "PortAudio stream error: " << Pa_GetErrorText(err) << "\n";
        return 1;
}

int close_portaudio(PaStream *stream) {
    PaError err;

    err = Pa_StopStream( stream );
    if ( err != paNoError ) goto error;

    err = Pa_CloseStream( stream );
    if ( err != paNoError ) goto error;

    err = Pa_Terminate();
    if ( err != paNoError ) goto error;

    return 0;

    error:
        std::cout << "PortAudio close default stream error: " << Pa_GetErrorText(err) << "\n";
        return 1;
}

int handle_event(noteEvent event) {
    uint8_t currentWrite = mainWrite;
    uint8_t nextWrite = get_next_noteEvent_position(currentWrite);
    if (nextWrite != audioRead) {
        noteEvents[currentWrite] = event;
        mainWrite = nextWrite;
    }
    return 0;
}


int start_program() {
    // This iniializes the sfml window
    sf::RenderWindow window(sf::VideoMode({256, 144}), "SFML works!");
    window.setFramerateLimit(60);
    window.setKeyRepeatEnabled(false);
    int note_pressed = 0;
    // Program loop while window is open
    while (window.isOpen())
    {
        // Event loop that goes over and checks for events
        while (const std::optional event = window.pollEvent())
        {

            // Closes program if window is closed
            if (event->is<sf::Event::Closed>())
            {
                window.clear(sf::Color::Black);
                window.close();
            }
            // See if a button has been pressed
            if (const auto* keyPressed = event->getIf<sf::Event::KeyPressed>())
                {
                    if (scanCodeMap.find(keyPressed->scancode) != scanCodeMap.end()) {
                        char notePressed = scanCodeMap[keyPressed->scancode];
                        if (notes.find(notePressed) != notes.end())
                        {
                            noteEvent event = {keyboardEvent::PRESSED,notePressed};
                            handle_event(event);
                            note_pressed ++;
                        }
                    }
                    // checking if the button pressed was space
                    if (keyPressed->scancode == sf::Keyboard::Scancode::Space)
                        note_pressed ++;

                    if (keyPressed->scancode == sf::Keyboard::Scancode::RShift) {
                        if (octave_shift < 3)
                            octave_shift ++;
                    }

                    if (keyPressed->scancode == sf::Keyboard::Scancode::LShift) {
                        if (octave_shift > -2)
                        octave_shift --;
                    }
                }
            // checking to see if a key was released
            if (const auto* keyReleased = event->getIf<sf::Event::KeyReleased>())
                {
                    if (scanCodeMap.find(keyReleased->scancode) != scanCodeMap.end()) {
                        char noteReleased = scanCodeMap[keyReleased->scancode];
                        if (notes.find(noteReleased) != notes.end())
                        {
                            noteEvent event = {keyboardEvent::RELEASED,noteReleased};
                            handle_event(event);
                            note_pressed --;
                        }
                    }
                    // checking if the button pressed was space
                    if (keyReleased->scancode == sf::Keyboard::Scancode::Space)
                        note_pressed --;
                }

        }
        window.clear(sf::Color::Black);

        // outer rectangle
        sf::RectangleShape rectangle({150.f, 50.f});
        rectangle.setPosition({50.f,50.f});
        rectangle.setOutlineThickness(3.0f);
        rectangle.setFillColor({0,0,0,0});

        // inner rectangle
        sf::RectangleShape overlayRectangle({150.f*volume,50.f});
        overlayRectangle.setPosition({50.f,50.f});

        window.draw(overlayRectangle);
        window.draw(rectangle);
        window.display();
    }

    return 0;

}

//initialize everything and run the program
int main() {
    PaStream *stream = nullptr;

    int status = init_portaudio(stream);
    if (status == 0) {

        start_program();

        close_portaudio(stream);

        return 0;
    }

    return 1;

}
