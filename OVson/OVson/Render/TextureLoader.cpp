#include "TextureLoader.h"
#include <Windows.h>
#include <gl/GL.h>

// stb_image for PNG loading from memory
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "../Utils/stb_image.h"

namespace BedDefense {
TextureLoader *TextureLoader::s_instance = nullptr;
HMODULE TextureLoader::s_hModule = nullptr;

TextureLoader::TextureLoader() : m_initialized(false) {}

TextureLoader *TextureLoader::getInstance() {
  if (!s_instance) {
    s_instance = new TextureLoader();
  }
  return s_instance;
}

void TextureLoader::destroy() {
  if (s_instance) {
    for (auto &pair : s_instance->m_textures) {
      if (pair.second != 0) {
        glDeleteTextures(1, &pair.second);
      }
    }
    delete s_instance;
    s_instance = nullptr;
  }
}

void TextureLoader::setModule(HMODULE hModule) { s_hModule = hModule; }

void TextureLoader::init() {
  if (m_initialized)
    return;

  struct BlockResource {
    const char *name;
    int resourceId;
  };

  m_initialized = true;
}

unsigned int TextureLoader::loadFromResource(int resourceId) {
  if (!s_hModule)
    return 0;

  HRSRC hRes = FindResource(s_hModule, MAKEINTRESOURCE(resourceId), RT_RCDATA);
  if (!hRes)
    return 0;

  HGLOBAL hData = LoadResource(s_hModule, hRes);
  if (!hData)
    return 0;

  void *pData = LockResource(hData);
  DWORD size = SizeofResource(s_hModule, hRes);
  if (!pData || size == 0)
    return 0;

  int width, height, channels;
  unsigned char *imgData =
      stbi_load_from_memory((const stbi_uc *)pData, (int)size, &width, &height,
                            &channels, STBI_rgb_alpha);

  if (!imgData)
    return 0;

  unsigned int textureId;
  glGenTextures(1, &textureId);
  glBindTexture(GL_TEXTURE_2D, textureId);

  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);

  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA,
               GL_UNSIGNED_BYTE, imgData);

  stbi_image_free(imgData);
  glBindTexture(GL_TEXTURE_2D, 0);

  return textureId;
}

int TextureLoader::getResourceIdForBlock(const std::string &textureName) {
  static const struct {
    const char *name;
    int id;
  } mapping[] = {
      {"wool_white", 201},
      {"glass", 233},
      {"planks_oak", 234},
      {"obsidian", 246},
      {"end_stone", 247},
      {"terracotta", 248},
  };

  for (const auto &m : mapping) {
    if (textureName == m.name)
      return m.id;
  }
  return 0;
}

unsigned int TextureLoader::getTexture(const std::string &textureName) {
  auto it = m_textures.find(textureName);
  if (it != m_textures.end()) {
    return it->second;
  }

  int resId = getResourceIdForBlock(textureName);
  if (resId == 0) {
    m_textures[textureName] = 0;
    return 0;
  }

  unsigned int texId = loadFromResource(resId);
  m_textures[textureName] = texId;
  return texId;
}

bool TextureLoader::hasTexture(const std::string &textureName) {
  return getTexture(textureName) != 0;
}
} // namespace BedDefense
