/* The line at the foot of the start screen: this port asks for no donations, so it suggests something better to do with them. One of
 * them at each start, by chance, none again before all have been seen (sdmc:/switch/gow3/kindness.dat has the ones seen). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "../include/gow3_settings.h"
#include "../include/ui_start.h"

static const char *const s_lines[][3] = { /* Portuguese, English, Spanish; after "If you like this port, consider" */
    {"doar para o banco de alimentos da sua cidade", "donating to your local food bank", "donar al banco de alimentos de tu ciudad"},
    {"ligar para a sua avó", "calling your grandma", "llamar a tu abuela"},
    {"adotar um cão ou gato de um abrigo", "adopting a stray from your local animal shelter", "adoptar un perro o un gato de un refugio cercano"},
    {"sorrir para um desconhecido", "smiling at a stranger", "sonreírle a un desconocido"},
    {"preparar uma refeição para quem vive na rua", "cooking a meal for someone without a home", "cocinar para alguien que vive en la calle"},
    {"doar sangue", "giving blood", "donar sangre"},
    {"perguntar a um amigo como ele está de verdade", "asking a friend how they are really doing", "preguntarle a un amigo cómo está de verdad"},
    {"plantar uma árvore", "planting a tree", "plantar un árbol"},
    {"recolher o lixo da praia ou do parque", "picking up litter at the beach or the park", "recoger la basura de la playa o del parque"},
    {"doar as roupas que você não usa mais", "donating the clothes you no longer wear", "donar la ropa que ya no usas"},
    {"ajudar um vizinho com as compras", "helping a neighbor with the groceries", "ayudar a un vecino con las compras"},
    {"visitar alguém que mora sozinho", "visiting someone who lives alone", "visitar a alguien que vive solo"},
    {"agradecer a um professor que marcou a sua vida", "thanking a teacher who made a difference to you", "agradecerle a un profesor que te marcó"},
    {"ser voluntário por uma tarde em um abrigo de animais", "volunteering for an afternoon at an animal shelter", "ser voluntario una tarde en un refugio de animales"},
    {"ler uma história para uma criança da família", "reading a story to a child in your family", "leerle un cuento a un niño de tu familia"},
    {"deixar um pote de água para os animais da rua", "leaving out a bowl of water for street animals", "dejar un plato de agua para los animales de la calle"},
    {"perdoar alguém, ou pedir desculpas primeiro", "forgiving someone, or saying sorry first", "perdonar a alguien, o pedir perdón primero"},
    {"doar livros para uma biblioteca ou escola", "giving books to a library or a school", "donar libros a una biblioteca o escuela"},
    {"ensinar a alguém algo que você sabe fazer", "teaching someone something you are good at", "enseñarle a alguien algo que sabes hacer"},
    {"aprender primeiros socorros", "learning first aid", "aprender primeros auxilios"},
    {"dar passagem no trânsito hoje", "letting someone go ahead of you in traffic", "ceder el paso en el tráfico hoy"},
    {"elogiar alguém com sinceridade", "giving someone an honest compliment", "hacerle a alguien un cumplido sincero"},
    {"escutar alguém sem olhar para o celular", "listening to someone with your phone put away", "escuchar a alguien sin mirar el celular"},
    {"cozinhar para quem sempre cozinha para você", "cooking for the person who always cooks for you", "cocinar para quien siempre cocina para ti"},
    {"doar brinquedos novos para um hospital infantil", "giving new toys or games to a children's hospital", "donar juguetes nuevos a un hospital infantil"},
    {"comprar de um pequeno negócio do bairro", "buying from a small shop in your neighborhood", "comprar en un pequeño negocio de tu barrio"},
    {"abraçar alguém que você ama", "hugging someone you love", "abrazar a alguien que quieres"},
    {"mandar mensagem para um amigo que você não vê há anos", "writing to a friend you have not seen in years", "escribirle a un amigo que no ves hace años"},
    {"pagar o café da próxima pessoa na fila", "paying for the next person's coffee", "pagarle el café a la próxima persona en la fila"},
    {"convidar alguém para jogar com você", "inviting someone who feels left out to play", "invitar a jugar a alguien que se siente solo"},
};
#define LINES (int)(sizeof(s_lines) / sizeof(s_lines[0]))
_Static_assert(sizeof(s_lines) / sizeof(s_lines[0]) <= 32, "the ones seen are bits of a word");
#define SEEN_PATH "sdmc:/switch/gow3/kindness.dat"

const char *ui_kindness(uint32_t chance) {
    static char text[256];
    static int line = -1;
    if (line < 0) {
        const uint32_t all = LINES == 32 ? ~0u : (1u << LINES) - 1;
        uint32_t seen = 0;
        FILE *f = fopen(SEEN_PATH, "rb");
        if (f) {
            if (fread(&seen, 4, 1, f) != 1) seen = 0;
            fclose(f);
        }
        seen &= all;
        if (seen == all) seen = 0;
        int left = 0;
        for (int i = 0; i < LINES; i++) left += !(seen >> i & 1);
        int pick = (int)(chance % (uint32_t)left);
        for (line = 0; (seen >> line & 1) || pick-- > 0; line++) {}
        seen |= 1u << line;
        if ((f = fopen(SEEN_PATH, "wb"))) {
            fwrite(&seen, 4, 1, f);
            fclose(f);
        }
    }
    snprintf(text, sizeof(text), "%s %s%s", gow3_tr("Se você gostou deste port, que tal", "If you like this port, consider", "Si te gusta este port, considera"),
             gow3_tr(s_lines[line][0], s_lines[line][1], s_lines[line][2]), gow3_tr("?", ".", "."));
    return text;
}
