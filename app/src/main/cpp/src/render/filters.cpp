#include "render/catalog.h"
#include "render/find_entry.h"

namespace kortavo::render {
namespace {

using enum FilterGroup;

constexpr FilterEntry kFilters[] = {
    // Cinema: what a movie looks like in the theater.
    {"teal", "Teal & orange", Cinema, {{-0.03f, 0.01f, 0.05f}, {1.04f, 1.0f, 0.98f}, {1.14f, 1.0f, 0.88f}, 1.14f, 1.10f}},
    {"bleach", "Bleach bypass", Cinema, {{0, 0, 0}, {0.95f, 0.95f, 0.95f}, {1.05f, 1.05f, 1.05f}, 1.32f, 0.55f}},
    {"blockbuster", "Blockbuster", Cinema, {.gain = {1.06f, 1, 0.95f}, .contrast = 1.06f, .curve = 0.45f, .vibrance = 0.15f, .density = 0.15f, .shadows = {-0.05f, 0.02f, 0.08f}, .highlights = {0.05f, 0.01f, -0.05f}, .skin = 0.7f}},
    {"print", "Print film", Cinema, {.lift = {0.005f, 0.005f, 0.012f}, .gain = {1.03f, 1, 0.94f}, .saturation = 0.96f, .curve = 0.65f, .density = 0.35f, .shadows = {-0.02f, 0.012f, 0.025f}, .highlights = {0.025f, 0.01f, -0.03f}, .skin = 0.4f}},
    {"print-cool", "Cool print", Cinema, {.gain = {0.98f, 1.01f, 1}, .saturation = 0.94f, .curve = 0.55f, .density = 0.3f, .shadows = {-0.03f, 0.02f, 0.03f}, .highlights = {0, 0.015f, -0.01f}, .skin = 0.4f}},
    {"amber-cyan", "Amber cyan", Cinema, {.gain = {1.08f, 1, 0.9f}, .contrast = 1.04f, .saturation = 0.9f, .curve = 0.35f, .shadows = {-0.08f, 0.03f, 0.07f}, .highlights = {0.09f, 0.03f, -0.09f}, .skin = 0.5f}},
    {"epic", "Epic", Cinema, {.gamma = {0.94f, 0.95f, 0.98f}, .gain = {1.05f, 1, 0.96f}, .contrast = 1.12f, .saturation = 0.78f, .curve = 0.5f, .density = 0.2f, .shadows = {-0.02f, 0, 0.04f}, .highlights = {0.04f, 0.015f, -0.04f}}},
    {"anamorphic", "Anamorphic", Cinema, {.gain = {0.99f, 1, 1.03f}, .halo = {0.1f, 0.3f, 0.75f}, .curve = 0.45f, .vibrance = 0.1f, .shadows = {-0.03f, 0.01f, 0.05f}, .highlights = {0.03f, 0.01f, -0.02f}, .skin = 0.6f}},
    {"art-house", "Art house", Cinema, {.lift = {0.035f, 0.04f, 0.035f}, .gain = {0.95f, 0.94f, 0.88f}, .contrast = 0.94f, .saturation = 0.8f, .curve = 0.2f, .shadows = {-0.01f, 0.02f, 0}, .highlights = {0.03f, 0.015f, -0.03f}}},
    {"silver", "Silver", Cinema, {.gain = {1.02f, 1.02f, 1.05f}, .contrast = 1.12f, .saturation = 0.42f, .curve = 0.45f, .shadows = {-0.015f, 0, 0.03f}, .grain = 0.15f}},
    {"storybook", "Storybook", Cinema, {.lift = {0.03f, 0.012f, 0.02f}, .gamma = {1.08f, 1, 1.02f}, .gain = {1.04f, 0.97f, 0.93f}, .saturation = 1.08f, .vibrance = 0.2f, .shadows = {0.05f, -0.01f, 0.02f}, .highlights = {0.05f, 0, 0.01f}}},
    // Film: like rolls of film, with their contrast, their dyes and their grain.
    {"film", "Film", Film, {{0.05f, 0.045f, 0.05f}, {1.0f, 1.0f, 0.97f}, {0.96f, 0.94f, 0.88f}, 0.94f, 0.86f}},
    {"portrait-400", "Portrait 400", Film, {.lift = {0.025f, 0.02f, 0.015f}, .gamma = {1.1f, 1.07f, 1.04f}, .gain = {1.02f, 0.99f, 0.93f}, .contrast = 0.94f, .saturation = 0.92f, .curve = 0.15f, .shadows = {0, 0.012f, 0.01f}, .highlights = {0.035f, 0.012f, -0.02f}, .grain = 0.12f}},
    {"portrait-800", "Portrait 800", Film, {.lift = {0.02f, 0.012f, 0.012f}, .gamma = {1.06f, 1.02f, 0.98f}, .gain = {1.05f, 0.99f, 0.9f}, .saturation = 1.02f, .curve = 0.35f, .density = 0.2f, .highlights = {0.05f, 0.015f, -0.04f}, .grain = 0.25f}},
    {"gold-200", "Gold 200", Film, {.lift = {0.03f, 0.018f, 0}, .gamma = {1.08f, 1.03f, 0.94f}, .gain = {1.06f, 1, 0.84f}, .saturation = 1.08f, .curve = 0.25f, .highlights = {0.05f, 0.03f, -0.05f}, .grain = 0.2f}},
    {"chrome-64", "Chrome 64", Film, {.gain = {1.05f, 0.99f, 0.93f}, .red = {1.12f, -0.06f, -0.06f}, .green = {-0.02f, 1.04f, -0.02f}, .blue = {-0.03f, -0.02f, 1.05f}, .curve = 0.7f, .density = 0.45f, .shadows = {0, -0.01f, 0.025f}, .highlights = {0.03f, 0.015f, -0.02f}, .grain = 0.08f}},
    {"vivid-50", "Vivid 50", Film, {.gain = {1, 1.02f, 1.03f}, .contrast = 1.06f, .saturation = 1.38f, .curve = 0.6f, .density = 0.4f, .shadows = {0.015f, -0.02f, 0.04f}}},
    {"slide-100", "Slide 100", Film, {.gain = {0.99f, 1, 1.04f}, .saturation = 1.12f, .curve = 0.5f, .density = 0.2f, .shadows = {-0.01f, 0, 0.02f}}},
    {"fine-100", "Fine 100", Film, {.gain = {1.05f, 0.99f, 0.97f}, .saturation = 1.22f, .red = {1.06f, -0.03f, -0.03f}, .curve = 0.45f, .density = 0.35f, .shadows = {-0.02f, 0, 0.03f}}},
    {"green-400", "Green 400", Film, {.lift = {0.012f, 0.025f, 0.018f}, .gamma = {1, 1.06f, 1}, .gain = {0.98f, 1.01f, 0.95f}, .curve = 0.3f, .shadows = {-0.03f, 0.035f, 0.01f}, .highlights = {0.015f, 0.01f, -0.01f}, .skin = 0.3f, .grain = 0.22f}},
    {"muted-chrome", "Muted chrome", Film, {.gain = {1, 0.98f, 0.94f}, .contrast = 1.05f, .saturation = 0.72f, .curve = 0.4f, .density = 0.25f, .shadows = {-0.02f, 0.01f, 0.025f}, .highlights = {0.02f, 0.01f, -0.02f}}},
    {"soft-cine", "Soft cine", Film, {.lift = {0.04f, 0.043f, 0.045f}, .gamma = {1.04f, 1.05f, 1.04f}, .gain = {0.93f, 0.93f, 0.9f}, .contrast = 0.9f, .saturation = 0.76f, .shadows = {-0.01f, 0.012f, 0.012f}}},
    {"negative-500", "Negative 500", Film, {.lift = {0.02f, 0.022f, 0.035f}, .gamma = {1.02f, 1.02f, 1.06f}, .gain = {0.98f, 0.97f, 0.98f}, .saturation = 0.88f, .curve = 0.3f, .shadows = {-0.025f, 0.005f, 0.04f}, .highlights = {0.04f, 0.01f, -0.03f}, .skin = 0.5f, .grain = 0.3f}},
    // Drama: for a story and its genre.
    {"thriller", "Thriller", Drama, {.gamma = {0.93f, 0.98f, 0.99f}, .gain = {0.95f, 1, 0.98f}, .contrast = 1.08f, .saturation = 0.7f, .curve = 0.45f, .shadows = {-0.06f, 0.02f, 0.035f}, .highlights = {0.01f, 0.02f, -0.03f}, .skin = 0.3f}},
    {"horror", "Horror", Drama, {.gamma = {0.84f, 0.9f, 0.88f}, .gain = {0.92f, 1, 0.93f}, .contrast = 1.18f, .saturation = 0.45f, .curve = 0.4f, .shadows = {-0.03f, 0.03f, 0.015f}, .highlights = {0, 0.02f, -0.02f}, .grain = 0.3f}},
    {"sci-fi", "Sci-fi", Drama, {.gain = {0.92f, 1, 1.08f}, .contrast = 1.08f, .saturation = 0.75f, .halo = {0.1f, 0.22f, 0.35f}, .curve = 0.4f, .shadows = {-0.06f, 0.01f, 0.07f}, .highlights = {-0.02f, 0.02f, 0.03f}, .skin = 0.4f}},
    {"green-code", "Green code", Drama, {.gamma = {0.9f, 1.03f, 0.9f}, .gain = {0.9f, 1.03f, 0.88f}, .contrast = 1.1f, .saturation = 0.62f, .curve = 0.35f, .shadows = {-0.05f, 0.07f, -0.02f}, .highlights = {-0.02f, 0.05f, -0.03f}}},
    {"wasteland", "Wasteland", Drama, {.gain = {1.12f, 0.99f, 0.8f}, .contrast = 1.12f, .saturation = 1.05f, .curve = 0.45f, .density = 0.35f, .shadows = {-0.04f, 0.02f, 0.05f}, .highlights = {0.1f, 0.03f, -0.1f}, .skin = 0.6f}},
    {"war", "War", Drama, {.lift = {0.015f, 0.015f, 0.008f}, .gain = {1.01f, 1, 0.92f}, .contrast = 1.2f, .saturation = 0.4f, .curve = 0.35f, .shadows = {-0.01f, 0.015f, -0.005f}, .highlights = {0.02f, 0.015f, -0.02f}, .grain = 0.35f}},
    {"western", "Western", Drama, {.lift = {0.02f, 0.008f, -0.01f}, .gamma = {1.06f, 1, 0.9f}, .gain = {1.08f, 0.99f, 0.8f}, .contrast = 1.06f, .saturation = 0.82f, .curve = 0.35f, .density = 0.2f, .highlights = {0.05f, 0.02f, -0.05f}, .grain = 0.15f}},
    {"candle", "Candlelight", Drama, {.gamma = {1, 0.93f, 0.8f}, .gain = {1.1f, 0.95f, 0.74f}, .saturation = 0.95f, .halo = {0.45f, 0.25f, 0.08f}, .curve = 0.4f, .shadows = {0.045f, 0.005f, -0.03f}, .highlights = {0.05f, 0.02f, -0.05f}}},
    {"sorrow", "Sorrow", Drama, {.lift = {0.015f, 0.02f, 0.035f}, .gain = {0.9f, 0.95f, 1}, .contrast = 0.98f, .saturation = 0.5f, .curve = 0.2f, .shadows = {-0.02f, 0, 0.03f}}},
    {"blood-moon", "Blood moon", Drama, {.gamma = {1, 0.76f, 0.76f}, .gain = {1.12f, 0.78f, 0.76f}, .contrast = 1.12f, .saturation = 0.75f, .curve = 0.4f, .shadows = {0.1f, -0.03f, -0.01f}, .highlights = {0.06f, -0.01f, -0.02f}}},
    {"gothic", "Gothic", Drama, {.gamma = {0.93f, 0.88f, 0.98f}, .gain = {0.99f, 0.93f, 1}, .contrast = 1.12f, .saturation = 0.72f, .curve = 0.45f, .density = 0.25f, .shadows = {0.02f, -0.03f, 0.07f}, .highlights = {0.05f, 0.01f, -0.03f}, .skin = 0.3f}},
    // Night: for the dark and its lamps, and to make it dark.
    {"neon", "Neon city", Night, {{0.03f, -0.03f, 0.08f}, {1.0f, 0.94f, 1.10f}, {1.08f, 0.96f, 1.14f}, 1.18f, 1.30f}},
    {"tungsten-800", "Tungsten 800", Night, {.lift = {0.01f, 0.015f, 0.03f}, .gamma = {0.98f, 1, 1.06f}, .gain = {0.95f, 0.99f, 1.05f}, .saturation = 0.98f, .halo = {0.9f, 0.2f, 0.05f}, .curve = 0.35f, .shadows = {-0.05f, 0.025f, 0.05f}, .highlights = {0.04f, 0, -0.01f}, .skin = 0.5f, .grain = 0.28f}},
    {"day-for-night", "Day for night", Night, {.gamma = {0.7f, 0.77f, 0.9f}, .gain = {0.52f, 0.62f, 0.84f}, .contrast = 1.04f, .saturation = 0.5f, .shadows = {-0.02f, 0, 0.05f}}},
    {"moonlight", "Moonlight", Night, {.gamma = {0.86f, 0.92f, 1}, .gain = {0.8f, 0.92f, 1.1f}, .contrast = 1.08f, .saturation = 0.55f, .halo = {0.15f, 0.2f, 0.3f}, .curve = 0.3f, .shadows = {-0.03f, 0, 0.06f}}},
    {"cyber", "Cyberpunk", Night, {.gamma = {0.98f, 0.9f, 1.06f}, .gain = {1.05f, 0.94f, 1.12f}, .contrast = 1.12f, .saturation = 1.2f, .halo = {0.45f, 0.12f, 0.55f}, .curve = 0.4f, .shadows = {-0.08f, 0.03f, 0.12f}, .highlights = {0.12f, -0.03f, 0.06f}}},
    {"street-lamp", "Street lamp", Night, {.gamma = {1, 0.92f, 0.8f}, .gain = {1.08f, 0.94f, 0.72f}, .contrast = 1.08f, .saturation = 0.85f, .halo = {0.5f, 0.28f, 0.06f}, .curve = 0.4f, .shadows = {0, 0.015f, 0.01f}, .highlights = {0.05f, 0.02f, -0.05f}}},
    {"midnight", "Midnight", Night, {.lift = {0, 0.005f, 0.03f}, .gamma = {0.82f, 0.88f, 1.02f}, .gain = {0.88f, 0.95f, 1.1f}, .contrast = 1.1f, .saturation = 0.8f, .curve = 0.4f, .shadows = {-0.05f, -0.01f, 0.1f}, .highlights = {0.02f, 0.01f, 0}, .skin = 0.4f}},
    {"neon-noir", "Neon noir", Night, {.gamma = {0.86f, 0.82f, 0.92f}, .gain = {1.04f, 0.95f, 1.06f}, .contrast = 1.25f, .saturation = 0.95f, .halo = {0.5f, 0.08f, 0.35f}, .curve = 0.4f, .density = 0.2f, .shadows = {-0.06f, 0.03f, 0.07f}, .highlights = {0.09f, -0.03f, 0.03f}}},
    {"after-dark", "After dark", Night, {.gamma = {0.9f, 0.9f, 0.92f}, .gain = {0.98f, 0.98f, 0.96f}, .contrast = 1.16f, .saturation = 0.85f, .curve = 0.45f, .shadows = {-0.03f, 0.02f, 0.03f}, .highlights = {0.05f, 0.02f, -0.05f}, .skin = 0.5f, .grain = 0.15f}},
    // Portrait: kind to skin.
    {"clear", "Clear", Portrait, {{0, 0, 0}, {1.04f, 1.04f, 1.04f}, {1.04f, 1.04f, 1.05f}, 1.10f, 1.15f}},
    {"pop", "Pop", Portrait, {{0, 0, 0}, {1.02f, 1.02f, 1.02f}, {1.03f, 1.03f, 1.03f}, 1.15f, 1.55f}},
    {"rose", "Rose", Portrait, {{0.04f, 0.0f, 0.03f}, {1.06f, 1.0f, 1.04f}, {1.05f, 0.95f, 1.0f}, 0.98f, 1.0f}},
    {"natural", "Natural skin", Portrait, {.gamma = {1.05f, 1.04f, 1.03f}, .gain = {1.02f, 1, 0.98f}, .saturation = 0.96f, .curve = 0.2f, .vibrance = 0.12f, .highlights = {0.015f, 0.005f, -0.01f}}},
    {"diffusion", "Soft mist", Portrait, {.lift = {0.015f, 0.015f, 0.015f}, .gamma = {1.04f, 1.03f, 1.02f}, .gain = {0.97f, 0.96f, 0.95f}, .contrast = 0.95f, .saturation = 0.95f, .halo = {0.42f, 0.38f, 0.34f}, .curve = 0.15f}},
    {"peach", "Peach", Portrait, {.lift = {0.03f, 0.01f, 0.008f}, .gamma = {1.1f, 1.03f, 1}, .gain = {1.03f, 0.98f, 0.93f}, .contrast = 0.97f, .saturation = 0.98f, .shadows = {0.03f, 0, 0}, .highlights = {0.05f, 0.01f, -0.02f}}},
    {"porcelain", "Porcelain", Portrait, {.gamma = {1.12f, 1.13f, 1.16f}, .gain = {0.99f, 1, 1.03f}, .contrast = 1.02f, .saturation = 0.78f, .curve = 0.2f, .highlights = {0, 0.005f, 0.015f}}},
    {"bronze", "Bronze", Portrait, {.gamma = {1.02f, 0.97f, 0.9f}, .gain = {1.07f, 0.98f, 0.86f}, .contrast = 1.04f, .saturation = 0.95f, .curve = 0.4f, .density = 0.25f, .shadows = {0.02f, 0, -0.01f}, .highlights = {0.05f, 0.02f, -0.04f}}},
    {"airy", "Airy", Portrait, {.lift = {0.03f, 0.03f, 0.035f}, .gamma = {1.24f, 1.24f, 1.25f}, .gain = {1, 1, 0.99f}, .contrast = 0.94f, .saturation = 0.88f, .halo = {0.15f, 0.15f, 0.15f}, .highlights = {0.015f, 0.005f, -0.005f}}},
    {"editorial", "Editorial", Portrait, {.gain = {1.02f, 1, 1}, .contrast = 1.08f, .saturation = 0.82f, .curve = 0.5f, .density = 0.15f, .shadows = {-0.02f, 0, 0.03f}, .highlights = {0.02f, 0.01f, -0.01f}, .skin = 0.8f}},
    {"pastel", "Pastel", Portrait, {.lift = {0.09f, 0.08f, 0.1f}, .gamma = {1.14f, 1.12f, 1.15f}, .gain = {0.89f, 0.89f, 0.89f}, .contrast = 0.9f, .saturation = 0.86f, .vibrance = 0.25f, .shadows = {0.02f, -0.01f, 0.04f}, .highlights = {0.03f, 0, 0.01f}}},
    // Nature: for a place, a season and an hour.
    {"golden", "Golden hour", Nature, {{0.02f, 0.01f, -0.02f}, {1.08f, 1.0f, 0.90f}, {1.10f, 1.0f, 0.86f}, 1.05f, 1.12f}},
    {"nordic", "Nordic", Nature, {{0.0f, 0.01f, 0.03f}, {0.98f, 1.0f, 1.05f}, {0.92f, 0.99f, 1.08f}, 1.06f, 0.78f}},
    {"forest", "Forest", Nature, {{0.0f, 0.02f, 0.0f}, {0.96f, 1.05f, 0.96f}, {0.96f, 1.04f, 0.90f}, 1.08f, 0.95f}},
    {"sunset", "Sunset", Nature, {.gamma = {1.06f, 0.97f, 0.95f}, .gain = {1.12f, 0.96f, 0.86f}, .saturation = 1.12f, .halo = {0.3f, 0.14f, 0.04f}, .curve = 0.3f, .shadows = {0.03f, -0.02f, 0.05f}, .highlights = {0.1f, 0.01f, -0.07f}}},
    {"blue-hour", "Blue hour", Nature, {.lift = {0.01f, 0.012f, 0.03f}, .gamma = {0.94f, 0.98f, 1.1f}, .gain = {0.9f, 0.96f, 1.1f}, .saturation = 0.92f, .curve = 0.3f, .shadows = {-0.03f, -0.005f, 0.07f}, .highlights = {0.05f, 0.01f, -0.01f}}},
    {"ocean", "Ocean", Nature, {.gain = {0.95f, 1.02f, 1.05f}, .contrast = 1.06f, .saturation = 1.08f, .curve = 0.3f, .vibrance = 0.2f, .shadows = {-0.07f, 0.03f, 0.06f}, .highlights = {0, 0.01f, 0.01f}, .skin = 0.7f}},
    {"tropical", "Tropical", Nature, {.gamma = {1.03f, 1.04f, 1.02f}, .gain = {1.04f, 1.03f, 0.98f}, .saturation = 1.18f, .curve = 0.35f, .vibrance = 0.3f, .shadows = {-0.04f, 0.03f, 0.03f}, .highlights = {0.03f, 0.02f, -0.03f}, .skin = 0.7f}},
    {"autumn", "Autumn", Nature, {.gain = {1.06f, 1, 0.9f}, .saturation = 1.05f, .red = {0.86f, 0.2f, -0.06f}, .green = {0.1f, 0.86f, 0.02f}, .blue = {0, 0.05f, 0.93f}, .curve = 0.35f, .density = 0.25f, .highlights = {0.04f, 0.015f, -0.04f}}},
    {"alpine", "Alpine", Nature, {.gamma = {1.02f, 1.03f, 1.05f}, .gain = {0.97f, 1.01f, 1.06f}, .contrast = 1.1f, .saturation = 1.02f, .curve = 0.35f, .vibrance = 0.15f, .shadows = {-0.02f, 0, 0.04f}}},
    {"desert", "Desert", Nature, {.lift = {0.02f, 0.012f, 0}, .gamma = {1.07f, 1.01f, 0.95f}, .gain = {1.06f, 0.99f, 0.88f}, .contrast = 1.03f, .saturation = 0.88f, .curve = 0.25f, .shadows = {0.01f, 0, 0.02f}, .highlights = {0.05f, 0.02f, -0.05f}}},
    {"moss", "Moss", Nature, {.lift = {0.01f, 0.018f, 0.01f}, .gamma = {0.95f, 0.98f, 0.92f}, .gain = {0.97f, 1, 0.9f}, .saturation = 0.78f, .red = {0.92f, 0.1f, -0.02f}, .curve = 0.35f, .density = 0.3f, .shadows = {-0.03f, 0.025f, -0.005f}, .highlights = {0.02f, 0.015f, -0.03f}}},
    // Vintage: color as it was in other times.
    {"faded", "Faded", Vintage, {{0.10f, 0.10f, 0.11f}, {1.0f, 1.0f, 1.0f}, {0.84f, 0.83f, 0.80f}, 0.88f, 0.72f}},
    {"sepia", "Sepia", Vintage, {{0.05f, 0.02f, -0.03f}, {1.10f, 1.0f, 0.86f}, {1.05f, 0.96f, 0.78f}, 1.0f, 0.25f}},
    {"two-strip", "Two-strip", Vintage, {.gain = {1.04f, 1, 0.98f}, .saturation = 1.1f, .red = {1, 0, 0}, .green = {0.05f, 0.6f, 0.35f}, .blue = {0.08f, 0.47f, 0.45f}, .curve = 0.35f, .grain = 0.25f}},
    {"three-strip", "Three-strip", Vintage, {.red = {1.36f, -0.18f, -0.18f}, .green = {-0.14f, 1.28f, -0.14f}, .blue = {-0.14f, -0.14f, 1.28f}, .curve = 0.45f, .density = 0.4f, .highlights = {0.02f, 0.01f, -0.02f}, .grain = 0.08f}},
    {"home-movie", "Home movie", Vintage, {.lift = {0.05f, 0.03f, 0.01f}, .gamma = {1.08f, 1, 0.92f}, .gain = {1.04f, 0.96f, 0.8f}, .contrast = 1.08f, .saturation = 1.05f, .halo = {0.3f, 0.16f, 0.06f}, .curve = 0.2f, .highlights = {0.05f, 0.02f, -0.05f}, .grain = 0.5f}},
    {"instant", "Instant", Vintage, {.lift = {0.06f, 0.065f, 0.075f}, .gamma = {1.08f, 1.08f, 1.04f}, .gain = {0.93f, 0.91f, 0.83f}, .contrast = 0.95f, .saturation = 0.82f, .shadows = {-0.02f, 0.02f, 0.03f}, .highlights = {0.05f, 0.03f, -0.05f}}},
    {"seventies", "1970s", Vintage, {.lift = {0.05f, 0.03f, 0.008f}, .gamma = {1.05f, 1, 0.9f}, .gain = {1.02f, 0.94f, 0.77f}, .contrast = 0.98f, .saturation = 0.9f, .shadows = {0.03f, 0.01f, -0.02f}, .highlights = {0.05f, 0.025f, -0.05f}, .grain = 0.25f}},
    {"eighties", "1980s", Vintage, {.lift = {0.03f, 0.01f, 0.05f}, .gamma = {1.04f, 1, 1.06f}, .gain = {1.02f, 0.96f, 0.99f}, .saturation = 1.15f, .halo = {0.28f, 0.18f, 0.28f}, .shadows = {0.02f, -0.03f, 0.07f}, .highlights = {0.06f, -0.01f, 0.02f}, .grain = 0.15f}},
    {"nineties", "1990s", Vintage, {.lift = {0.02f, 0.03f, 0.028f}, .gamma = {1, 1.03f, 1}, .gain = {0.97f, 0.98f, 0.92f}, .contrast = 1.06f, .saturation = 0.86f, .curve = 0.2f, .shadows = {-0.03f, 0.03f, 0.02f}, .highlights = {0.03f, 0.02f, -0.03f}, .grain = 0.25f}},
    {"cross", "Cross process", Vintage, {.lift = {-0.02f, 0, 0.07f}, .gamma = {0.98f, 1.1f, 0.96f}, .gain = {1.08f, 1.06f, 0.8f}, .contrast = 1.12f, .saturation = 1.2f, .curve = 0.4f, .shadows = {-0.05f, 0.01f, 0.08f}, .highlights = {0.03f, 0.06f, -0.08f}}},
    {"infrared", "Infrared", Vintage, {.saturation = 1.25f, .halo = {0.25f, 0.15f, 0.18f}, .red = {0.1f, 1.25f, -0.35f}, .green = {0.55f, 0.2f, 0.25f}, .blue = {0.05f, 0.2f, 0.75f}, .curve = 0.4f, .grain = 0.2f}},
    // Black and white: what lamps, glass and paper make of a picture without its colors.
    {"mono", "Black & white", Mono, {{0, 0, 0}, {1, 1, 1}, {1, 1, 1}, 1.08f, 0}},
    {"noir", "Noir", Mono, {{-0.04f, -0.04f, -0.04f}, {0.92f, 0.92f, 0.92f}, {1.08f, 1.08f, 1.08f}, 1.45f, 0}},
    {"silver-400", "Silver 400", Mono, {.contrast = 1.12f, .red = {0.36f, 0.5f, 0.14f}, .green = {0.36f, 0.5f, 0.14f}, .blue = {0.36f, 0.5f, 0.14f}, .curve = 0.6f, .grain = 0.5f}},
    {"grey-400", "Grey 400", Mono, {.lift = {0.02f, 0.02f, 0.02f}, .gamma = {1.08f, 1.08f, 1.08f}, .gain = {0.96f, 0.96f, 0.96f}, .contrast = 0.98f, .red = {0.3f, 0.55f, 0.15f}, .green = {0.3f, 0.55f, 0.15f}, .blue = {0.3f, 0.55f, 0.15f}, .curve = 0.15f, .grain = 0.3f}},
    {"red-glass", "Red filter", Mono, {.contrast = 1.06f, .red = {0.95f, 0.25f, -0.2f}, .green = {0.95f, 0.25f, -0.2f}, .blue = {0.95f, 0.25f, -0.2f}, .curve = 0.55f, .grain = 0.12f}},
    {"green-glass", "Green filter", Mono, {.contrast = 1.04f, .red = {0.05f, 0.9f, 0.05f}, .green = {0.05f, 0.9f, 0.05f}, .blue = {0.05f, 0.9f, 0.05f}, .curve = 0.35f, .grain = 0.12f}},
    {"orthochrome", "Silent movie", Mono, {.lift = {0.03f, 0.026f, 0.018f}, .gamma = {1.02f, 1.02f, 1.02f}, .contrast = 1.1f, .halo = {0.3f, 0.3f, 0.3f}, .red = {0.02f, 0.53f, 0.45f}, .green = {0.02f, 0.53f, 0.45f}, .blue = {0.02f, 0.53f, 0.45f}, .curve = 0.3f, .highlights = {0.025f, 0.01f, -0.02f}, .grain = 0.45f}},
    {"high-key", "High key", Mono, {.gamma = {1.75f, 1.75f, 1.75f}, .gain = {1.06f, 1.06f, 1.06f}, .contrast = 1.04f, .saturation = 0, .halo = {0.15f, 0.15f, 0.15f}, .curve = 0.2f}},
    {"low-key", "Low key", Mono, {.gamma = {0.68f, 0.68f, 0.68f}, .gain = {1.04f, 1.04f, 1.04f}, .contrast = 1.1f, .saturation = 0, .curve = 0.45f, .grain = 0.15f}},
    {"platinum", "Platinum", Mono, {.lift = {0.05f, 0.045f, 0.035f}, .gamma = {1.08f, 1.07f, 1.05f}, .gain = {0.93f, 0.92f, 0.89f}, .contrast = 0.95f, .saturation = 0, .shadows = {0.02f, 0.005f, -0.02f}, .highlights = {0.025f, 0.012f, -0.025f}}},
    {"selenium", "Selenium", Mono, {.contrast = 1.08f, .saturation = 0, .curve = 0.45f, .shadows = {0.022f, -0.01f, 0.016f}, .highlights = {0.01f, 0, 0.005f}}},
    {"cyanotype", "Cyanotype", Mono, {.lift = {0, 0.03f, 0.12f}, .gain = {0.95f, 0.97f, 0.92f}, .contrast = 1.05f, .saturation = 0, .shadows = {-0.14f, 0, 0.16f}, .highlights = {-0.06f, 0.01f, 0.05f}}},
};

constexpr std::string_view kGroups[] = {"Cinema", "Film", "Drama", "Night", "Portrait", "Nature", "Vintage", "B&W"};  // as FilterGroup

}  // namespace

std::span<const FilterEntry> filters() { return kFilters; }
const FilterEntry* findFilter(std::string_view id) { return findEntry(filters(), id); }
std::span<const std::string_view> filterGroups() { return kGroups; }

}  // namespace kortavo::render
