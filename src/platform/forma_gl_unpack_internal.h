#ifndef FORMA_GL_UNPACK_INTERNAL_H
#define FORMA_GL_UNPACK_INTERNAL_H

/* OpenGL 3.3 pixel unpack state shared by image and font-atlas uploads. */
typedef struct FormaGLUnpackState {
    GLint buffer, alignment, row_length, image_height;
    GLint skip_pixels, skip_rows, skip_images;
    GLint swap_bytes, lsb_first;
} FormaGLUnpackState;

static void forma_gl_unpack_begin(FormaGLUnpackState *state) {
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &state->buffer);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &state->alignment);
    glGetIntegerv(GL_UNPACK_ROW_LENGTH, &state->row_length);
    glGetIntegerv(GL_UNPACK_IMAGE_HEIGHT, &state->image_height);
    glGetIntegerv(GL_UNPACK_SKIP_PIXELS, &state->skip_pixels);
    glGetIntegerv(GL_UNPACK_SKIP_ROWS, &state->skip_rows);
    glGetIntegerv(GL_UNPACK_SKIP_IMAGES, &state->skip_images);
    glGetIntegerv(GL_UNPACK_SWAP_BYTES, &state->swap_bytes);
    glGetIntegerv(GL_UNPACK_LSB_FIRST, &state->lsb_first);

    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_IMAGE_HEIGHT, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    glPixelStorei(GL_UNPACK_SKIP_IMAGES, 0);
    glPixelStorei(GL_UNPACK_SWAP_BYTES, GL_FALSE);
    glPixelStorei(GL_UNPACK_LSB_FIRST, GL_FALSE);
}

static void forma_gl_unpack_end(const FormaGLUnpackState *state) {
    glPixelStorei(GL_UNPACK_ALIGNMENT, state->alignment);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, state->row_length);
    glPixelStorei(GL_UNPACK_IMAGE_HEIGHT, state->image_height);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, state->skip_pixels);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, state->skip_rows);
    glPixelStorei(GL_UNPACK_SKIP_IMAGES, state->skip_images);
    glPixelStorei(GL_UNPACK_SWAP_BYTES, state->swap_bytes);
    glPixelStorei(GL_UNPACK_LSB_FIRST, state->lsb_first);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, (GLuint)state->buffer);
}

#endif
