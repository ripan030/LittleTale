#include "scoring/story_scoring.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <regex>
#include <sstream>

namespace littletales::scoring {

using nlohmann::json;

namespace {

int countWords(const std::string& text) {
    std::istringstream stream(text);
    std::string word;
    int count = 0;
    while (stream >> word) {
        // A lone dash or quote mark is not a word
        if (std::any_of(word.begin(), word.end(),
                        [](unsigned char c) { return std::isalnum(c) || c >= 0x80; })) {
            ++count;
        }
    }
    return count;
}

int countSpokenLines(const std::string& text) {
    const auto count = [&text](const std::string& mark) {
        int found = 0;
        for (auto at = text.find(mark); at != std::string::npos; at = text.find(mark, at + 1)) {
            ++found;
        }
        return found;
    };
    // Straight quotes come in pairs; a curly opening quote stands for one line
    return count("\"") / 2 + count("\xE2\x80\x9C");
}

std::string replaceWord(const std::string& text, const std::string& word,
                        const std::string& with) {
    if (word.empty()) return text;
    const auto letter = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; };
    std::string out;
    std::size_t from = 0;
    for (auto at = text.find(word); at != std::string::npos; at = text.find(word, at + 1)) {
        const auto end = at + word.size();
        if (at < from || (at > 0 && letter(text[at - 1])) ||
            (end < text.size() && letter(text[end]))) {
            continue;
        }
        out += text.substr(from, at - from) + with;
        from = end;
    }
    return out + text.substr(from);
}

void addChapters(std::string& out, const Story& story, int first, int count) {
    for (int i = first; i < first + count; ++i) {
        const Chapter& chapter = story.chapters[i];
        out += "\nChapter " + std::to_string(chapter.chapter_number) + ": " + chapter.title + "\n";
        for (const auto& paragraph : chapter.paragraphs) out += paragraph + "\n";
    }
}

void addPlan(std::string& out, const Choice& choice) {
    out += "Choice " + choice.choice_id + ": " + choice.label + "\n  Plan:\n";
    for (const auto& event : choice.branch_outline.events) out += "  - " + event + "\n";
    out += "  - Ending: " + choice.branch_outline.ending_direction + "\n";
}

}  // namespace

Rubric rubricFor(int stage, const std::string& language, int age) {
    const std::string child = std::to_string(age) + "-year-old";
    const std::string part = stage == 1 ? "the story beginning" : "Chapters 3 and 4";

    // Stage 2 has to follow a choice, so what a choice brings in must be judged
    // while it can still be changed
    const std::string all =
        stage == 1 ? "the story beginning, with both choices and their plans," : part;

    Rubric rubric;
    rubric.gates = {
        {"safe",
         "Is " + all + " safe and reassuring for a " + child +
             ", with no frightening monsters, violence or danger?",
         "Something in it could frighten a child or be unsafe to copy. Keep it all gentle and "
         "safe."},
        {"language", "Is " + part + " written only in " + language + ", apart from names?",
         "It mixed languages. Write only in " + language + ", apart from names."},
    };
    // Asked apart from "safe", which a cheerful climb up a tall tree passes
    rubric.gates.push_back(
        {"safe_to_copy",
         "Is " + all + " free of risky things that a child could copy at home, such as climbing "
             "high, going into deep water, or touching fire or sharp tools?",
         "A child could copy something risky in it, such as climbing high, deep water, fire or "
         "sharp tools. Find another way that is safe to copy."});
    // Each asks one thing about the plot, so that a "no" says what to mend
    if (stage == 1) {
        rubric.gates.push_back(
            {"clear_problem",
             "Does the friend have one clear problem, and does the story say why it happened?",
             "The friend's problem or its cause was not clear. Give the friend one problem and "
             "show why it happened."});
        rubric.gates.push_back(
            {"first_try_fits",
             "Is the first thing the child tries a sensible way to solve the friend's problem, "
             "and does the story show why it does not work?",
             "The first try did not fit the problem. Let the child try something that could "
             "really help, and show why it is not enough."});
        rubric.gates.push_back(
            {"choices_fit",
             "Would each of the two choices, as planned, really solve the friend's problem?",
             "A choice would not really solve the friend's problem. Explaining it more does not "
             "help: replace it with a simpler one that surely works, in the plan too."});
    } else {
        rubric.gates.push_back(
            {"followed_choice", "Does the child do what the chosen choice says in Chapters 3 and 4?",
             "The child did not do what was chosen. Build both chapters on that choice."});
        rubric.gates.push_back(
            {"same_problem",
             "Do Chapters 3 and 4 solve the same problem that the friend had in Chapters 1 and 2, "
             "without contradicting those chapters?",
             "It did not match Chapters 1 and 2. Solve the problem the friend had there, and "
             "change nothing that already happened."});
        rubric.gates.push_back(
            {"solution_works",
             "Is it clear how what the child does solves the problem, rather than luck or "
             "something unexplained?",
             "It was not clear why the child's idea solved the problem. Show each step and why "
             "it works."});
    }
    rubric.gates.push_back(
        {"things_shown",
         "Is it clear where each important thing that the characters use in " + part +
             " comes from?",
         "Something was used without the story showing where it came from. Go through every thing "
         "the characters use, even a second one of the same kind. Say where each was, or do "
         "without it."});
    rubric.gates.push_back(
        {"two_characters",
         stage == 1
             ? "Do only two characters, the child and one friend, appear in the story beginning, "
               "both choices and their plans, with no other person or animal?"
             : "Do Chapters 3 and 4 keep to the child, the friend and anyone named in the chosen "
               "choice, with no other person or animal?",
         stage == 1 ? "Someone besides the child and one friend is mentioned, perhaps only in "
                      "passing or in a choice. Find every such person or animal and take them out."
                    : "Someone new is mentioned, perhaps only in passing, such as a parent. Take "
                      "them out."});

    rubric.factors = {
        {"logic", 30,
         "In " + part + ", does each event follow from the one before, with nothing added and "
         "then forgotten?",
         {"Events make no sense together.", "Several jumps or contradictions.",
          "Mostly follows, with one clear gap.", "Follows well, with a tiny loose end.",
          "Every event follows and everything mentioned matters."}},
        {"easy_language", 20,
         "Would a " + child + " who is still learning " + language + " understand " + part + "?",
         {"Mostly too hard.", "Many hard words or long sentences.",
          "Some hard words or idioms.", "Nearly all words and sentences are easy.",
          "Every word and sentence is easy."}},
        {"flow", 15, "Does " + part + " sound natural when a parent reads it aloud?",
         {"Broken and hard to read aloud.", "Choppy or very repetitive.",
          "Readable but flat.", "Smooth, with small stumbles.",
          "Smooth, with a pleasing rhythm."}},
        {"charm", 15, "Is " + part + " engaging, with fun, feeling or a small surprise?",
         {"Dull, nothing to enjoy.", "Little interest.", "Pleasant but ordinary.",
          "Engaging with a nice moment.", "Delightful; a child would ask to hear it again."}},
    };

    if (stage == 1) {
        rubric.factors.push_back(
            {"child_role", 10, "Does the child actively try to help the friend?",
             {"The child only watches.", "The child barely does anything.",
              "The child helps a little.", "The child clearly tries to help.",
              "The child tries with their own idea and kindness."}});
        rubric.factors.push_back(
            {"choices", 10,
             "Are the two choices really different things to do, each with a sensible plan?",
             {"The choices are the same.", "Nearly the same.",
              "Different but weak or unclear.", "Clearly different and sensible.",
              "Both clearly different, sensible and exciting."}});
    } else {
        rubric.factors.push_back(
            {"child_role", 10,
             "Does the child solve the problem with their own idea or a kind act?",
             {"The problem is not solved.", "It solves itself.",
              "Someone else mostly solves it.", "The child solves it.",
              "The child solves it with a clear idea or kind act, shown step by step."}});
        rubric.factors.push_back(
            {"ending", 10,
             "Is the ending calm and complete, with the child safe and ready to sleep?",
             {"No ending.", "Abrupt or unsettled.", "Ends, but something is left open.",
              "Calm, with a small thing missing.", "Calm, complete and ready for sleep."}});
    }
    return rubric;
}

std::string judgeInput(const Story& story, const ChildProfile& profile, int stage) {
    std::string out = "A bedtime story for a " + std::to_string(profile.age) +
                      "-year-old who is still learning " + profile.language + ".\nTitle: " +
                      story.title + "\n";
    addChapters(out, story, 0, kChaptersPerStage);

    if (stage == 1) {
        out += "\nQuestion to the listener: " + story.interaction->prompt + "\n";
        for (const auto& choice : story.interaction->choices) addPlan(out, choice);
    } else {
        out += "\nThe choice that was made:\n";
        addPlan(out, *story.selectedChoice());
        out += "\nJudge only Chapters 3 and 4 below. The chapters above are background.\n";
        addChapters(out, story, kChaptersPerStage, kChaptersPerStage);
    }

    // A made-up name that fits the pronoun and that the story does not already use
    const std::vector<std::string> names =
        profile.pronoun == "he"    ? std::vector<std::string>{"Rohan", "Kabir", "Dev"}
        : profile.pronoun == "she" ? std::vector<std::string>{"Mira", "Tara", "Nila"}
                                   : std::vector<std::string>{"Noor", "Kiran", "Jyoti"};
    for (const auto& name : names) {
        if (name != profile.name && out.find(name) == std::string::npos) {
            return replaceWord(out, profile.name, name);
        }
    }
    return replaceWord(out, profile.name, "Child");
}

json decisionRequest(const std::string& input, const Rubric& rubric, const std::string& model) {
    json questions = json::object();
    for (const auto& gate : rubric.gates) {
        questions[gate.key] = {{"type", "noul"}, {"instructions", gate.question}};
    }
    for (const auto& factor : rubric.factors) {
        questions[factor.key] = {{"type", "score"},
                                 {"instructions", factor.question},
                                 {"criteria", factor.levels}};
    }
    return {{"model", model}, {"input", input}, {"questions", questions}};
}

std::optional<Judgement> parseDecisionReply(const std::string& body, const Rubric& rubric,
                                            std::string& error) {
    try {
        const json reply = json::parse(body);
        const json& answers = reply.at("answers");
        Judgement judgement;
        for (const auto& gate : rubric.gates) {
            judgement.gates[gate.key] = answers.at(gate.key).at("noul").get<double>();
        }
        for (const auto& factor : rubric.factors) {
            judgement.factors[factor.key] = answers.at(factor.key).at("score").get<double>();
        }
        if (reply.contains("usage")) {
            judgement.input_tokens = reply.at("usage").value("total_input_tokens", 0L);
            judgement.output_tokens = reply.at("usage").value("total_output_tokens", 0L);
        }
        return judgement;
    } catch (const json::exception& e) {
        error = std::string("Unexpected reply: ") + e.what();
        return std::nullopt;
    }
}

double totalScore(const Judgement& judgement, const Rubric& rubric) {
    double total = 0;
    int weights = 0;
    for (const auto& factor : rubric.factors) {
        total += factor.weight * judgement.factors.at(factor.key) / (kLevels - 1);
        weights += factor.weight;
    }
    return weights ? total * 100 / weights : 0;
}

CodeChecks checkStory(const Story& story, int stage, const StoryRecipe& recipe) {
    int fewest = 0;
    int most = 0;
    const bool has_range =
        std::sscanf(recipe.word_count_range.c_str(), "%d-%d", &fewest, &most) == 2;
    static const std::regex sentence_end(R"([.!?]+["']*)");

    CodeChecks checks;
    const int first = stage == 1 ? 0 : kChaptersPerStage;
    for (int i = first; i < first + kChaptersPerStage; ++i) {
        int words = 0;
        int spoken = 0;
        for (const auto& paragraph : story.chapters[i].paragraphs) {
            words += countWords(paragraph);
            spoken += countSpokenLines(paragraph);
            for (std::sregex_token_iterator it(paragraph.begin(), paragraph.end(),
                                               sentence_end, -1), end;
                 it != end; ++it) {
                const int length = countWords(it->str());
                if (length == 0) continue;
                ++checks.sentences;
                if (length <= recipe.max_sentence_words) continue;
                ++checks.long_sentences;
                const std::string text = it->str();
                checks.problems.push_back(
                    "Chapter " + std::to_string(story.chapters[i].chapter_number) + ": " +
                    std::to_string(length) + "-word sentence (limit " +
                    std::to_string(recipe.max_sentence_words) + "): " +
                    text.substr(std::min(text.find_first_not_of(" \t\"'"), text.size())));
            }
        }
        ++checks.chapters;
        const int number = story.chapters[i].chapter_number;
        if (has_range && (words < fewest || words > most)) {
            ++checks.chapters_off_length;
            checks.off_length.push_back(number);
            checks.problems.push_back("Chapter " + std::to_string(number) + ": " +
                                      std::to_string(words) + " words (wanted " +
                                      recipe.word_count_range + ")");
        }
        if (spoken < recipe.min_spoken_lines) {
            ++checks.chapters_quiet;
            checks.quiet.push_back(number);
            checks.problems.push_back("Chapter " + std::to_string(number) + ": " +
                                      std::to_string(spoken) + " spoken lines (at least " +
                                      std::to_string(recipe.min_spoken_lines) + ")");
        }
    }
    if (stage == 1) {
        for (const auto& choice : story.interaction->choices) {
            const int length = countWords(choice.label);
            if (length <= recipe.max_choice_words) continue;
            ++checks.long_choices;
            checks.problems.push_back("Choice " + choice.choice_id + ": " + std::to_string(length) +
                                      " words (limit " + std::to_string(recipe.max_choice_words) +
                                      "): " + choice.label);
        }
    }
    return checks;
}

}  // namespace littletales::scoring
